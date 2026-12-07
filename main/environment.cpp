#include "environment.hpp"
#include "weather.hpp"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "nvs.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace band {
namespace {
struct Profile { char ssid[33]{}, password[65]{}; double lat=0,lon=0; uint8_t coords=0; };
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
void readConfig() {
    nvs_handle_t h;
    if (nvs_open("network",NVS_READONLY,&h)!=ESP_OK) return;
    Profile p{};
    size_t n=sizeof(p);
    if (nvs_get_blob(h,"profile1",&p,&n)!=ESP_OK || n!=sizeof(p) ||
        !memchr(p.ssid,0,sizeof(p.ssid)) || !memchr(p.password,0,sizeof(p.password)) ||
        p.coords>1 || !std::isfinite(p.lat) || !std::isfinite(p.lon) || fabs(p.lat)>90 || fabs(p.lon)>180) {
        p=Profile{}; n=sizeof(p.ssid);
        nvs_get_str(h,"ssid",p.ssid,&n); n=sizeof(p.password); nvs_get_str(h,"pass",p.password,&n);
    }
    nvs_close(h);
    std::lock_guard<std::mutex> lock(guard);
    profile=p;status.custom=p.coords;
}
void event(void*,esp_event_base_t base,int32_t id,void*) {
    if (base==WIFI_EVENT && id==WIFI_EVENT_AP_START) ++apStarts;
    if (base==IP_EVENT && id==IP_EVENT_STA_GOT_IP) hasIP=true;
    if ((base==WIFI_EVENT && id==WIFI_EVENT_STA_DISCONNECTED) ||
        (base==IP_EVENT && id==IP_EVENT_STA_LOST_IP)) hasIP=false;
}
bool fetch(double lat,double lon,Weather& out) {
    char url[320];
    snprintf(url,sizeof(url),"https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m,weather_code,is_day,wind_speed_10m,wind_gusts_10m,wind_direction_10m&wind_speed_unit=ms&forecast_days=1",lat,lon);
    esp_http_client_config_t cfg{};cfg.url=url;cfg.timeout_ms=5000;cfg.crt_bundle_attach=esp_crt_bundle_attach;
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
constexpr char page[]=R"HTML(<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>赛博养鱼改进版</title><style>body{font:17px system-ui;background:#09242c;color:#f1f3db;max-width:24em;margin:2em auto;padding:0 1em}label{display:block;margin:1em 0}input,button{font:inherit;width:100%;box-sizing:border-box;padding:.55em}button{background:#80dfc2;border:0}</style><h1>鱼缸设置</h1><p>只保存在这台鱼缸。留空沿用现有无线网络。保存坐标后，在设备的「天气地点」选择「自定」。</p><form method="post" action="/save"><label>Wi-Fi 名称<input name="ssid" maxlength="32"></label><label>Wi-Fi 密码<input name="password" type="password" maxlength="64"></label><label>天气纬度<input name="lat" type="number" step="any" min="-90" max="90"></label><label>天气经度<input name="lon" type="number" step="any" min="-180" max="180"></label><button>保存到鱼缸</button></form><p id="result"></p><script>document.querySelector('form').onsubmit=async e=>{e.preventDefault();try{const r=await fetch('/save',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(Object.fromEntries(new FormData(e.target)))});document.querySelector('#result').textContent=await r.text()}catch{document.querySelector('#result').textContent='连接中断，请重试。'}}</script></html>)HTML";
esp_err_t show(httpd_req_t* r) {
    httpd_resp_set_type(r,"text/html; charset=utf-8");
    return httpd_resp_send(r,page,HTTPD_RESP_USE_STRLEN);
}
bool parseCoord(const char* txt,double limit,double& out) {
    if (!txt || !*txt) return false;
    char* end=nullptr;out=strtod(txt,&end);
    return end!=txt && !*end && std::isfinite(out) && std::abs(out)<=limit;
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
    const char* ssid=field("ssid"), *pass=field("password"), *lat=field("lat"), *lon=field("lon");
    if (!ssid || !pass || !lat || !lon || strlen(ssid)>32 || strlen(pass)>64 || (!*ssid && *pass))
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid Wi-Fi fields");
    Profile next;
    {std::lock_guard<std::mutex> lock(guard);next=profile;}
    if (*ssid) {strlcpy(next.ssid,ssid,sizeof(next.ssid));strlcpy(next.password,pass,sizeof(next.password));}
    if (*lat || *lon) {
        if (!parseCoord(lat,90,next.lat) || !parseCoord(lon,180,next.lon))
            return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid coordinates");
        next.coords=1;
    }
    nvs_handle_t h;
    if (nvs_open("network",NVS_READWRITE,&h)!=ESP_OK) return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Storage unavailable");
    auto err=nvs_set_blob(h,"profile1",&next,sizeof(next));
    if (err==ESP_OK) err=nvs_commit(h);
    nvs_close(h);
    if (err!=ESP_OK) return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Save failed");
    {std::lock_guard<std::mutex> lock(guard); profile=next;status.saved=true;status.custom=next.coords;status.weather={};}
    ++revision;reload=true;
    httpd_resp_set_type(req,"text/plain; charset=utf-8");
    return httpd_resp_sendstr(req,"已保存。可以回到鱼缸。");
}
bool openSetup(httpd_handle_t& server) {
    wifi_config_t wifi{};
    memcpy(wifi.ap.ssid,"ReefBand",8);wifi.ap.ssid_len=8;wifi.ap.max_connection=1;
    wifi.ap.authmode=WIFI_AUTH_WPA2_PSK;
    char password[12];snprintf(password,sizeof(password),"%010lu",(unsigned long)esp_random());
    memcpy(wifi.ap.password,password,10);
    const unsigned previousStart=apStarts.load();
    if (esp_wifi_set_mode(WIFI_MODE_APSTA)!=ESP_OK || esp_wifi_set_config(WIFI_IF_AP,&wifi)!=ESP_OK) return false;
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
    if (httpd_start(&server,&cfg)!=ESP_OK) return false;
    httpd_uri_t get{};get.uri="/";get.method=HTTP_GET;get.handler=show;
    httpd_uri_t post{};post.uri="/save";post.method=HTTP_POST;post.handler=saveNetwork;
    if (httpd_register_uri_handler(server,&get)!=ESP_OK || httpd_register_uri_handler(server,&post)!=ESP_OK) {
        httpd_stop(server);server=nullptr;return false;
    }
    std::lock_guard<std::mutex> lock(guard);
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
void network(void*) {
    readConfig();
    if (esp_netif_init()!=ESP_OK || esp_event_loop_create_default()!=ESP_OK ||
        !esp_netif_create_default_wifi_sta() || !(apNet=esp_netif_create_default_wifi_ap())) {vTaskDelete(nullptr);return;}
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();init.nvs_enable=false;
    if (esp_wifi_init(&init)!=ESP_OK || esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK ||
        esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,event,nullptr)!=ESP_OK ||
        esp_event_handler_register(IP_EVENT,ESP_EVENT_ANY_ID,event,nullptr)!=ESP_OK ||
        esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK || esp_wifi_start()!=ESP_OK) {vTaskDelete(nullptr);return;}
    esp_sntp_config_t ntp=ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org"); esp_netif_sntp_init(&ntp);
    int64_t nextConnect=0,nextFetch=0,expires=0,setupEnds=0;
    unsigned previous=revision.load();httpd_handle_t server=nullptr;
    for (;;) {
        int64_t now=seconds();
        if (server && now>=setupEnds) setupWanted=false;
        if (setupWanted && !server) {
            if (openSetup(server)) setupEnds=now+300;
            else {setupWanted=false;esp_wifi_set_mode(WIFI_MODE_STA);}
        }
        if (!setupWanted && server) {
            httpd_stop(server);server=nullptr;esp_wifi_set_mode(WIFI_MODE_STA);
            std::lock_guard<std::mutex> lock(guard);status.setup=false;status.password[0]=0;
        }
        if (reload.exchange(false)) {esp_wifi_disconnect();hasIP=false;nextConnect=0;if(server)setupEnds=now+12;}
        if (!hasIP && now>=nextConnect) {station(); nextConnect=now+20;}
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
        vTaskDelay(pdMS_TO_TICKS(300));
    }
}
}
void startNetwork(int city) {location=city;xTaskCreate(network,"reef-weather",10240,nullptr,3,nullptr);}
void chooseCity(int city) {
    std::lock_guard<std::mutex> lock(guard);location=city;++revision;status.weather={};
}
void requestSetup(bool active) {setupWanted=active;}
NetworkView networkView() {std::lock_guard<std::mutex> lock(guard);return status;}
}
