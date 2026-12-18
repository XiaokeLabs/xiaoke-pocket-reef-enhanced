// SPDX-License-Identifier: MIT
#include "play_server.hpp"
#include "play.hpp"
#include "esp_timer.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <mutex>
#include "freertos/semphr.h"
#include "esp_log.h"

namespace band {
namespace {
extern const char playHtml[] asm("_binary_play_html_gz_start");
extern const char playEnd[] asm("_binary_play_html_gz_end");
// One HTTP worker, one outstanding transaction. The game thread alone touches
// the live tank. Neither task holds the lock across socket or display I/O.
struct Mailbox {
    std::mutex mutex;
    bool pending=false;
    StaticSemaphore_t storage{};
    SemaphoreHandle_t complete=nullptr;
    char basis[17]{};
    int64_t submitted=0,picked=0,answered=0;
    char command[play::requestLimit+1]{};
    char answer[play::replyLimit]{};
};
Mailbox box;
bool local(httpd_req_t* req,const PlayServer& server) {
    char host[32]{};
    if(httpd_req_get_hdr_value_str(req,"Host",host,sizeof(host))!=ESP_OK ||
       std::strcmp(host,server.invitation.address)) return false;
    sockaddr_storage peer{};socklen_t len=sizeof(peer);
    if(getpeername(httpd_req_to_sockfd(req),reinterpret_cast<sockaddr*>(&peer),&len)) return false;
    uint32_t address=0;
    if(peer.ss_family==AF_INET) address=reinterpret_cast<sockaddr_in*>(&peer)->sin_addr.s_addr;
#if CONFIG_LWIP_IPV6
    else if(peer.ss_family==AF_INET6) {
        auto& ip=reinterpret_cast<sockaddr_in6*>(&peer)->sin6_addr;
        if(!IN6_IS_ADDR_V4MAPPED(&ip)) return false;
        std::memcpy(&address,ip.s6_addr+12,sizeof(address));
    }
#endif
    else return false;
    return server.ip.netmask.addr && !((address^server.ip.ip.addr)&server.ip.netmask.addr);
}
esp_err_t serve(httpd_req_t* req) {
    auto& server=*static_cast<PlayServer*>(req->user_ctx);
    if(!local(req,server)) return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Local network only");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    if(!std::strcmp(req->uri,"/")) {
        httpd_resp_set_hdr(req,"X-Frame-Options","DENY");
        httpd_resp_set_type(req,"text/html; charset=utf-8");
        httpd_resp_set_hdr(req,"Content-Encoding","gzip");
        return httpd_resp_send(req,playHtml,playEnd-playHtml);
    }
    char pin[7]{};
    auto now=esp_timer_get_time();
    if(now<server.retryAt) {
        httpd_resp_set_status(req,"429 Too Many Requests");
        return httpd_resp_sendstr(req,"retry");
    }
    if(httpd_req_get_hdr_value_str(req,"X-Reef",pin,sizeof(pin))!=ESP_OK || std::strcmp(pin,server.invitation.pin)) {
        if(++server.failures>=5) {server.retryAt=now+30000000;server.failures=0;}
        return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Pair on device");
    }
    server.failures=0;
    if(!std::strcmp(req->uri,"/farewell.ima")) {
        httpd_resp_set_type(req,"application/octet-stream");
        return httpd_resp_send(req,reinterpret_cast<const char*>(march::data),sizeof(march::data));
    }
    const bool read=req->method==HTTP_GET;
    if(!read && (!req->content_len || req->content_len>play::requestLimit))
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid action");
    box.basis[0]=0;
    if(read && httpd_req_get_hdr_value_str(req,"X-Reef-Base",box.basis,sizeof(box.basis))!=ESP_OK)
        box.basis[0]=0;
    size_t used=0;
    if(!read) while(used<req->content_len) {
        auto n=httpd_req_recv(req,box.command+used,req->content_len-used);
        if(n<=0) return ESP_FAIL;
        used+=n;
    }
    if(std::memchr(box.command,0,used)) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid action");
    box.command[used]=0;
    {
        std::lock_guard<std::mutex> lock(box.mutex);
        // A completion racing a timeout must never wake the following request.
        xSemaphoreTake(box.complete,0);
        box.submitted=esp_timer_get_time();
        box.pending=true;
    }
    if(xSemaphoreTake(box.complete,pdMS_TO_TICKS(2000))!=pdTRUE) {
        std::lock_guard<std::mutex> lock(box.mutex);
        if(box.pending) {box.pending=false;box.answer[0]=0;}
    }
    if(!box.answer[0]) {httpd_resp_set_status(req,"503 Service Unavailable");return httpd_resp_sendstr(req,"Busy");}
    httpd_resp_set_type(req,read?"application/json":"text/plain; charset=utf-8");
    const size_t size=std::strlen(box.answer);
    const auto result=httpd_resp_send(req,box.answer,size);
    if(read) {
        // Only aggregate timings cross the UART. Never log credentials or art.
        static unsigned count=0,bytes=0,wait=0,encode=0,send=0;
        static int64_t since=now;
        ++count;bytes+=size;
        wait=std::max(wait,unsigned(box.picked-box.submitted));
        encode=std::max(encode,unsigned(box.answered-box.picked));
        send=std::max(send,unsigned(esp_timer_get_time()-box.answered));
        if(now-since>=60000000) {
            ESP_LOGI("reef-lan","reads=%u avg_B=%u max_us wait=%u encode=%u send=%u",
                     count,bytes/count,wait,encode,send);
            count=bytes=wait=encode=send=0;since=now;
        }
    }
    return result;
}
}
bool pollPlay(Tank& tank,Live& live) {
    std::lock_guard<std::mutex> lock(box.mutex);
    if(!box.pending) return false;
    box.picked=esp_timer_get_time();
    box.pending=false;
    bool save=false;
    if(!box.command[0]) {
        const char* basis=box.basis[0]?box.basis:nullptr;
        if(!play::describe(tank,box.answer,sizeof(box.answer),&live,basis)) box.answer[0]=0;
    } else {
        const char* result=play::dispatch(tank,box.command,&live);
        std::strcpy(box.answer,result);
        save=play::needsSave(box.command,result);
    }
    box.answered=esp_timer_get_time();
    xSemaphoreGive(box.complete);
    return save;
}
void PlayServer::stop() {
    if(handle) httpd_stop(handle);
    handle=nullptr;invitation={};ip={};
}
bool PlayServer::start(esp_netif_t* station,const esp_netif_ip_info_t& address) {
    if(esp_netif_get_netif_impl_name(station,interface.ifr_name)!=ESP_OK || !interface.ifr_name[0]) return false;
    ip=address;failures=0;retryAt=0;
    auto& view=invitation;
    view.session=esp_random();
    std::snprintf(view.address,sizeof(view.address),IPSTR ":8080",IP2STR(&ip.ip));
    std::snprintf(view.pin,sizeof(view.pin),"%06u",unsigned(esp_random()%1000000));
    if(!view.encode()) return false;
    if(!box.complete) box.complete=xSemaphoreCreateBinaryStatic(&box.storage);
    if(!box.complete) return false;
    httpd_config_t config=HTTPD_DEFAULT_CONFIG();
    // Header and payload can be separate small writes on a reused connection.
    config.open_fn=[](httpd_handle_t,int fd)->esp_err_t {
        const int on=1;
        setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,&on,sizeof(on));
        return ESP_OK;
    };
    config.server_port=8080;config.ctrl_port+=1;config.if_name=&interface;config.stack_size=5120;
    config.max_open_sockets=3;config.lru_purge_enable=true;config.recv_wait_timeout=2;config.send_wait_timeout=3;
    if(httpd_start(&handle,&config)!=ESP_OK) {handle=nullptr;return false;}
    for(const char* route:{"/","/state","/action","/farewell.ima"}) {
        httpd_uri_t uri{};uri.uri=route;uri.method=std::strcmp(route,"/action")?HTTP_GET:HTTP_POST;
        uri.handler=serve;uri.user_ctx=this;
        if(httpd_register_uri_handler(handle,&uri)!=ESP_OK) {stop();return false;}
    }
    return true;
}
}
