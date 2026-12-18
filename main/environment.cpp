#include "place_rows.hpp"
#include "environment.hpp"
#include "frame_stats.hpp"
#include "setup_dns.hpp"
#include "play_server.hpp"
#include "weather.hpp"
#include "hardware.hpp"
#include "network_backend.hpp"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "esp_netif_sntp.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "lwip/udp.h"
#include "nvs.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string_view>

namespace band {
namespace {
struct Profile { char ssid[33]{}, password[65]{}; double lat=0,lon=0; uint8_t coords=0; };
struct Credentials { char ssid[33]{}, password[65]{}; };
struct PlaceSelection { char key[80]{}; uint8_t active=0; };
PlaceSelection place{};
bool inheritedWifi=false;
std::unique_ptr<reef_board::CellularNetwork> cellular;
extern const char portalHtml[] asm("_binary_setup_html_start");
extern const char placeTable[] asm("_binary_places_bin_start");
extern const char placeTableEnd[] asm("_binary_places_bin_end");
NetworkView status{};
Profile profile{};
std::mutex guard;
std::atomic<int> location{0};
std::atomic<unsigned> revision{0};
std::atomic<bool> hasIP{false}, setupWanted{false}, reload{false};
std::atomic<unsigned> apStarts{0};
esp_netif_t* apNet=nullptr;
struct ifreq apInterface{};
int64_t seconds() {return esp_timer_get_time()/1000000;}
// Use the full province/city/district path: administrative codes can repeat.
bool lookupPlace(std::string_view key, double& lat, double& lon) {
    if (key.empty() || key.size()>=sizeof(place.key)) return false;
    PlaceRows rows(placeTable,placeTableEnd-placeTable);
    std::string_view row;
    while (rows.next(row)) {
        if (row.size()>key.size() && row[key.size()]=='\t' && row.substr(0,key.size())==key) {
            if (key.find_first_of("\r\n")!=key.npos || std::count(key.begin(),key.end(),'\t')!=2) return false;
            const char* first=row.data()+key.size()+1;
            char* comma=nullptr;
            const double x=strtod(first,&comma);
            if (comma==first || *comma!=',') return false;
            char* tail=nullptr;
            const double y=strtod(comma+1,&tail);
            if (tail==comma+1 || *tail!='\t' || !std::isfinite(x) || !std::isfinite(y) || fabs(x)>180 || fabs(y)>90) return false;
            lat=y;lon=x;return true;
        }
    }
    return false;
}
bool writeSetting(const char* key,const void* value,size_t length) {
    std::lock_guard<std::mutex> lock(storageMount);
    nvs_handle_t h;
    if (nvs_open("network",NVS_READWRITE,&h)!=ESP_OK) return false;
    const bool ok=nvs_set_blob(h,key,value,length)==ESP_OK && nvs_commit(h)==ESP_OK;
    nvs_close(h);return ok;
}
void applySelection(const PlaceSelection& next) {
    place=next;location=next.active;status.city=next.active;
    const char* district=strrchr(next.key,'\t');
    strlcpy(status.customName,district?district+1:"自定",sizeof(status.customName));
    status.weather={};++revision;
}
void readConfig(int initialCity) {
    location=initialCity;place.active=initialCity;status.city=initialCity;
    std::lock_guard<std::mutex> lock(storageMount);
    nvs_handle_t h;
    if (nvs_open("network",NVS_READONLY,&h)!=ESP_OK) return;
    Profile p{};
    size_t n=sizeof(p);
    const bool old=nvs_get_blob(h,"profile1",&p,&n)==ESP_OK && n==sizeof(p) &&
        memchr(p.ssid,0,sizeof(p.ssid)) && memchr(p.password,0,sizeof(p.password)) &&
        p.coords<=1 && std::isfinite(p.lat) && std::isfinite(p.lon) && fabs(p.lat)<=90 && fabs(p.lon)<=180;
    if (!old) p={};
    Credentials base{},local{};
    n=sizeof(base.ssid);
    const bool hasBase=nvs_get_str(h,"ssid",base.ssid,&n)==ESP_OK && base.ssid[0];
    n=sizeof(base.password);nvs_get_str(h,"pass",base.password,&n);
    n=sizeof(local);
    const bool hasLocal=nvs_get_blob(h,"wifi_local",&local,&n)==ESP_OK && n==sizeof(local) &&
        local.ssid[0] && memchr(local.ssid,0,sizeof(local.ssid)) && memchr(local.password,0,sizeof(local.password));
    inheritedWifi=!hasLocal && hasBase && (!p.ssid[0] || (!strcmp(base.ssid,p.ssid) && !strcmp(base.password,p.password)));
    if (hasLocal || inheritedWifi) {
        const auto& wifi=hasLocal?local:base;
        strlcpy(p.ssid,wifi.ssid,sizeof(p.ssid));strlcpy(p.password,wifi.password,sizeof(p.password));
    }
    PlaceSelection next{};n=sizeof(next);
    if (nvs_get_blob(h,"place",&next,&n)!=ESP_OK || n!=sizeof(next) ||
        next.active>customCity || !memchr(next.key,0,sizeof(next.key))) {
        next={};next.active=initialCity;
    }
    if (next.key[0]) {
        if (lookupPlace(next.key,p.lat,p.lon)) p.coords=1;
        else next.key[0]=0;
    }
    if (next.active==customCity && !p.coords) next.active=0;
    nvs_close(h);
    profile=p;status.custom=p.coords;applySelection(next);
}
void event(void*,esp_event_base_t base,int32_t id,void*) {
    if (base==WIFI_EVENT && id==WIFI_EVENT_AP_START) ++apStarts;
    if(cellular) return;
    if (base==IP_EVENT && id==IP_EVENT_STA_GOT_IP) hasIP=true;
    if ((base==WIFI_EVENT && id==WIFI_EVENT_STA_DISCONNECTED) ||
        (base==IP_EVENT && id==IP_EVENT_STA_LOST_IP)) hasIP=false;
}
bool fetch(double lat,double lon,Weather& out) {
    ForecastActivity activity;
    char url[320];
    snprintf(url,sizeof(url),"https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m,weather_code,is_day,wind_speed_10m,wind_gusts_10m,wind_direction_10m&wind_speed_unit=ms&forecast_days=1",lat,lon);
    esp_http_client_config_t cfg{};cfg.url=url;cfg.timeout_ms=5000;cfg.crt_bundle_attach=esp_crt_bundle_attach;
    std::unique_ptr<esp_transport_item_t,decltype(&esp_transport_destroy)> transport(nullptr,esp_transport_destroy);
    if(cellular) {
        if(!cellular->synchronizeClock()) return false;
        transport.reset(cellular->configureHttp(cfg));
        if(!transport) return false;
    }
    auto h=esp_http_client_init(&cfg); if (!h) return false;
    char body[1536]{}; bool ok=false;
    if (esp_http_client_open(h,0)==ESP_OK) {
        int64_t length=esp_http_client_fetch_headers(h);
        if (esp_http_client_get_status_code(h)==200 && length<int64_t(sizeof(body))) {
            int n=esp_http_client_read_response(h,body,sizeof(body)-1);
            if (n>0 && n<int(sizeof(body)) && esp_http_client_is_complete_data_received(h)) {
                body[n]=0;ok=parseWeather(body,out);
            }
        }
        esp_http_client_close(h);
    }
    esp_http_client_cleanup(h);return ok;
}
// This socket belongs to the temporary AP. Only the lwIP thread touches it.
udp_pcb* setupDns=nullptr;
void answerSetupDns(void*,udp_pcb* pcb,pbuf* query,const ip_addr_t* peer,u16_t port) {
    uint8_t msg[setup::dnsCapacity];
    const size_t copied=pbuf_copy_partial(query,msg,sizeof(msg),0);
    const size_t size=setup::dnsReply(msg,copied,ip_2_ip4(&pcb->local_ip)->addr);
    if (size) {
        if (auto* reply=pbuf_alloc(PBUF_TRANSPORT,size,PBUF_RAM)) {
            if (pbuf_take(reply,msg,size)==ERR_OK) udp_sendto(pcb,reply,peer,port);
            pbuf_free(reply);
        }
    }
    pbuf_free(query);
}
esp_err_t configureSetupDns(void* ap) {
    if (setupDns) {udp_remove(setupDns);setupDns=nullptr;}
    if (!ap) return ESP_OK;
    auto* iface=static_cast<netif*>(esp_netif_get_netif_impl(static_cast<esp_netif_t*>(ap)));
    if (!iface || ip_addr_isany(netif_ip_addr4(iface))) return ESP_FAIL;
    auto* pcb=udp_new_ip_type(IPADDR_TYPE_V4);
    if (!pcb) return ESP_ERR_NO_MEM;
    udp_bind_netif(pcb,iface);
    if (udp_bind(pcb,netif_ip_addr4(iface),53)!=ERR_OK) {udp_remove(pcb);return ESP_FAIL;}
    udp_recv(pcb,answerSetupDns,nullptr);
    setupDns=pcb;
    return ESP_OK;
}
// Retain ownership until both subsystems confirm shutdown. The network
// loop retries on the next tick without starting a second listener.
bool closeSetup(httpd_handle_t server) {
    if(esp_netif_tcpip_exec(configureSetupDns,nullptr)!=ESP_OK) return false;
    return httpd_stop(server)==ESP_OK;
}
esp_err_t redirectSetup(httpd_req_t* req) {
    httpd_resp_set_status(req,"302 Found");
    httpd_resp_set_hdr(req,"Location","http://192.168.4.1/");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_set_hdr(req,"Connection","close");
    return httpd_resp_sendstr(req,"<a href=\"http://192.168.4.1/\">ReefBand</a>");
}
// Never serve the form or its API under a phone's connectivity-check hostname.
template<esp_err_t (*handler)(httpd_req_t*)>
esp_err_t localSetup(httpd_req_t* req) {
    char host[32]{};
    if (httpd_req_get_hdr_value_str(req,"Host",host,sizeof(host))==ESP_OK &&
        (!strcmp(host,"192.168.4.1") || !strcmp(host,"192.168.4.1:80"))) return handler(req);
    if (req->method==HTTP_GET) return redirectSetup(req);
    return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Invalid setup host");
}
esp_err_t show(httpd_req_t* req) {
    httpd_resp_set_type(req,"text/html; charset=utf-8");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_sendstr(req,portalHtml);
}
esp_err_t places(httpd_req_t* req) {
    httpd_resp_set_type(req,"text/plain; charset=utf-8");
    PlaceRows rows(placeTable,placeTableEnd-placeTable);
    if(!rows.stream([req](const char* data,size_t size){
        return httpd_resp_send_chunk(req,data,size)==ESP_OK;
    })) return ESP_FAIL;
    return httpd_resp_send_chunk(req,nullptr,0);
}
esp_err_t settings(httpd_req_t* req) {
    std::unique_ptr<cJSON,decltype(&cJSON_Delete)> data(cJSON_CreateObject(),cJSON_Delete);
    {
        std::lock_guard<std::mutex> lock(guard);
        const char* name=place.active<cityCount?cities[place.active].name:(place.key[0]?place.key:"自定");
        if (!data || !cJSON_AddStringToObject(data.get(),"ssid",profile.ssid) ||
            !cJSON_AddBoolToObject(data.get(),"cellular",cellular!=nullptr) ||
            !cJSON_AddBoolToObject(data.get(),"inherited",inheritedWifi) ||
            !cJSON_AddBoolToObject(data.get(),"online",hasIP.load()) ||
            !cJSON_AddStringToObject(data.get(),"place",name))
            return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Storage unavailable");
    }
    char body[680];
    if (!cJSON_PrintPreallocated(data.get(),body,sizeof(body),false))
        return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Settings unavailable");
    httpd_resp_set_type(req,"application/json; charset=utf-8");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_sendstr(req,body);
}
esp_err_t saveNetwork(httpd_req_t* req) {
    char body[640]{},type[48]{};
    if (!req->content_len || req->content_len>=sizeof(body) ||
        httpd_req_get_hdr_value_str(req,"Content-Type",type,sizeof(type))!=ESP_OK || strcmp(type,"application/json"))
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid form");
    size_t used=0;
    while (used<req->content_len) {
        int got=httpd_req_recv(req,body+used,req->content_len-used);
        if (got<=0) return ESP_FAIL;
        used+=got;
    }
    std::unique_ptr<cJSON,decltype(&cJSON_Delete)> json(cJSON_ParseWithOpts(body,nullptr,true),cJSON_Delete);
    auto field=[&](const char* key){return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(json.get(),key));};
    const char* ssid=field("ssid"), *pass=field("password"), *key=field("place");
    if (key && cJSON_GetArraySize(json.get())==1) {
        double lat,lon;
        if (!lookupPlace(key,lat,lon)) return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Unknown place");
        PlaceSelection next{};next.active=customCity;strlcpy(next.key,key,sizeof(next.key));
        std::lock_guard<std::mutex> lock(guard);
        if (!writeSetting("place",&next,sizeof(next))) return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Save failed");
        profile.coords=1;profile.lat=lat;profile.lon=lon;status.custom=true;status.saved=true;applySelection(next);
    } else if (!cellular && ssid && *ssid && pass && cJSON_GetArraySize(json.get())==2 && strlen(ssid)<=32 && strlen(pass)<=64) {
        Credentials wifi{};strlcpy(wifi.ssid,ssid,sizeof(wifi.ssid));strlcpy(wifi.password,pass,sizeof(wifi.password));
        std::lock_guard<std::mutex> lock(guard);
        if (!writeSetting("wifi_local",&wifi,sizeof(wifi))) return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Save failed");
        strlcpy(profile.ssid,ssid,sizeof(profile.ssid));strlcpy(profile.password,pass,sizeof(profile.password));
        hasIP=false;inheritedWifi=false;status.saved=true;reload=true;
    } else return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid settings");
    return settings(req);
}
bool openSetup(httpd_handle_t& server,wifi_mode_t mode) {
    wifi_config_t wifi{};
    wifi.ap.ssid_len=sizeof(setupSsid)-1;memcpy(wifi.ap.ssid,setupSsid,wifi.ap.ssid_len);wifi.ap.max_connection=1;
    wifi.ap.authmode=WIFI_AUTH_WPA2_PSK;
    char password[12];snprintf(password,sizeof(password),"%010lu",(unsigned long)esp_random());
    memcpy(wifi.ap.password,password,10);
    const unsigned previousStart=apStarts.load();
    if (esp_wifi_set_mode(mode)!=ESP_OK || esp_wifi_set_config(WIFI_IF_AP,&wifi)!=ESP_OK) return false;
    // Before the AP is registered, its zero-initialized index can resolve to lo0.
    const int64_t deadline=esp_timer_get_time()+5000000;
    while (apStarts.load()==previousStart || !esp_netif_is_netif_up(apNet)) {
        if (!setupWanted) return false;
        if (esp_timer_get_time()>=deadline) {
            ESP_LOGW("reef-setup","AP interface did not become ready");
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    apInterface={};
    if (esp_netif_get_netif_impl_name(apNet,apInterface.ifr_name)!=ESP_OK || !apInterface.ifr_name[0]) return false;
    httpd_config_t cfg=HTTPD_DEFAULT_CONFIG();cfg.stack_size=6144;cfg.if_name=&apInterface;
    cfg.uri_match_fn=httpd_uri_match_wildcard;
    cfg.lru_purge_enable=true;
    if (httpd_start(&server,&cfg)!=ESP_OK) return false;
    httpd_uri_t get{};get.uri="/";get.method=HTTP_GET;get.handler=localSetup<show>;
    httpd_uri_t post{};post.uri="/save";post.method=HTTP_POST;post.handler=localSetup<saveNetwork>;
    httpd_uri_t state=get;state.uri="/settings";state.handler=localSetup<settings>;
    httpd_uri_t list=get;list.uri="/places.tsv";list.handler=localSetup<places>;
    httpd_uri_t probe=get;probe.uri="/*";probe.handler=redirectSetup;
    if (httpd_register_uri_handler(server,&get)!=ESP_OK || httpd_register_uri_handler(server,&post)!=ESP_OK ||
        httpd_register_uri_handler(server,&state)!=ESP_OK || httpd_register_uri_handler(server,&list)!=ESP_OK ||
        httpd_register_uri_handler(server,&probe)!=ESP_OK) {
        if(httpd_stop(server)==ESP_OK) server=nullptr;
        return false;
    }
    if (esp_netif_tcpip_exec(configureSetupDns,apNet)!=ESP_OK)
        ESP_LOGW("reef-setup","DNS unavailable, use the setup address");
    SetupQr qr;
    qr.encode(password);
    std::lock_guard<std::mutex> lock(guard);
    status.setupQr=qr;
    status.setup=true;status.saved=false;strlcpy(status.password,password,sizeof(status.password)); return true;
}
void station() {
    Profile copy;
    {std::lock_guard<std::mutex> lock(guard);copy=profile;}
    if (!copy.ssid[0]) return;
    wifi_config_t wifi{};
    memcpy(wifi.sta.ssid,copy.ssid,strlen(copy.ssid));memcpy(wifi.sta.password,copy.password,strlen(copy.password));
    if (esp_wifi_set_config(WIFI_IF_STA,&wifi)==ESP_OK) esp_wifi_connect();
}
struct Forecast {
    unsigned previous=revision.load();
    int64_t nextFetch=0,expires=0;
    void poll(int64_t now) {
        unsigned changed=revision.load();
        if (previous!=changed) {previous=changed;nextFetch=0;expires=0;}
        if (hasIP && now>=nextFetch) {
            const int city=location.load();double lat=0,lon=0;bool available=false;
            if (city>=0 && city<cityCount) {lat=cities[city].lat;lon=cities[city].lon;available=true;}
            else {std::lock_guard<std::mutex> lock(guard);lat=profile.lat;lon=profile.lon;available=profile.coords;}
            Weather fresh{};
            if (available && fetch(lat,lon,fresh)) {
                std::lock_guard<std::mutex> lock(guard);
                if (revision.load()==changed) {status.weather=fresh;expires=now+5400;}
                nextFetch=now+1800;
            } else nextFetch=now+90;
        }
        {std::lock_guard<std::mutex> lock(guard);status.online=hasIP.load();
         if (expires && now>=expires) {status.weather={};expires=0;}}
    }
};

// This task owns every modem operation, including registration and TLS.
// The Wi-Fi task remains available to service local hotspot requests.
void cellularWeather(void*) {
    Forecast forecast;
    int64_t nextConnect=0;
    for(;;) {
        if(seconds()>=nextConnect) {
            hasIP=cellular->connected();
            nextConnect=seconds()+20;
        }
        forecast.poll(seconds());
        vTaskDelay(pdMS_TO_TICKS(300));
    }
}
void network(void*) {
    const auto& hw=reef_board::hardware();
    if(hw.open_cellular) cellular=hw.open_cellular(hw.modem);
    const auto idleMode=WIFI_MODE_STA;
    const auto setupMode=cellular?WIFI_MODE_AP:WIFI_MODE_APSTA;
    esp_netif_t* stationNet=nullptr;
    if (esp_netif_init()!=ESP_OK || esp_event_loop_create_default()!=ESP_OK ||
        !(stationNet=esp_netif_create_default_wifi_sta()) || !(apNet=esp_netif_create_default_wifi_ap())) {vTaskDelete(nullptr);return;}
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();init.nvs_enable=false;
    if (esp_wifi_init(&init)!=ESP_OK || esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK ||
        esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,event,nullptr)!=ESP_OK ||
        esp_event_handler_register(IP_EVENT,ESP_EVENT_ANY_ID,event,nullptr)!=ESP_OK ||
        esp_wifi_set_mode(idleMode)!=ESP_OK || esp_wifi_start()!=ESP_OK) {vTaskDelete(nullptr);return;}
    if(!cellular) {
        esp_sntp_config_t ntp=ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org"); esp_netif_sntp_init(&ntp);
    }
    int64_t nextConnect=0,setupEnds=0;
    Forecast forecast;
    bool cellularWorker=false;
    httpd_handle_t server=nullptr;
    PlayServer play;
    int64_t nextPlay=0;
    for (;;) {
        int64_t now=seconds();
        if (server && now>=setupEnds) setupWanted=false;
        esp_netif_ip_info_t ip{};
        const bool ready=!cellular && hasIP && !setupWanted && !server &&
            esp_netif_get_ip_info(stationNet,&ip)==ESP_OK && ip.ip.addr && ip.netmask.addr;
        if(play.handle && (!ready || ip.ip.addr!=play.ip.ip.addr || ip.netmask.addr!=play.ip.netmask.addr)) {
            play.stop();std::lock_guard<std::mutex> lock(guard);status.play={};
        }
        if(ready && !play.handle && now>=nextPlay) {
            if(play.start(stationNet,ip)) {std::lock_guard<std::mutex> lock(guard);status.play=play.invitation;}
            else nextPlay=now+15;
        }
        if (setupWanted && !server) {
            if (openSetup(server,setupMode)) setupEnds=now+300;
            else {setupWanted=false;esp_wifi_set_mode(idleMode);}
        }
        if (!setupWanted && server && closeSetup(server)) {
            server=nullptr;esp_wifi_set_mode(idleMode);
            std::lock_guard<std::mutex> lock(guard);status.setup=false;status.password[0]=0;status.setupQr={};
        }
        if (reload.exchange(false) && !cellular) {esp_wifi_disconnect();hasIP=false;nextConnect=0;if(server)setupEnds=now+12;}
        if (now>=nextConnect) {
            if(cellular && !cellularWorker)
                cellularWorker=xTaskCreate(cellularWeather,"reef-cellular",10240,nullptr,framePriority,nullptr)==pdPASS;
            if(!cellular && !hasIP) station();
            nextConnect=seconds()+20;
        }
        if(!cellular) forecast.poll(now);
        vTaskDelay(pdMS_TO_TICKS(300));
    }
}
}
void startNetwork(int city) {readConfig(city);xTaskCreate(network,"reef-weather",reef_board::hardware().open_cellular?6144:10240,nullptr,framePriority,nullptr);}
bool chooseCity(int city) {
    std::lock_guard<std::mutex> lock(guard);
    if (city<0 || city>=cityCount+int(status.custom)) return false;
    auto next=place;next.active=city;
    if (!writeSetting("place",&next,sizeof(next))) return false;
    applySelection(next);
    return true;
}
void requestSetup(bool active) {setupWanted=active;}
NetworkView networkView() {std::lock_guard<std::mutex> lock(guard);return status;}
}
