#pragma once
#include "tank.hpp"
#include "cJSON.h"
#include <memory>
#include <cstring>
namespace band {
inline Sky interpret(int code) {
    switch(code) {
        case 0: case 1: return Sky::Clear;
        case 2: case 3: return Sky::Cloud;
        case 45: case 48: return Sky::Fog;
        case 51: case 53: case 55: case 56: case 57: case 61: case 63: case 65: case 66: case 67:
        case 80: case 81: case 82: return Sky::Rain;
        case 71: case 73: case 75: case 77: case 85: case 86: return Sky::Snow;
        case 95: case 96: case 99: return Sky::Storm;
        default: return Sky::Unknown;
    }
}
inline int dayOfForecast(const char* time) {
    if(!time || std::strlen(time)<10 || time[4]!='-' || time[7]!='-') return -1;
    for(int i:{0,1,2,3,5,6,8,9}) if(time[i]<'0' || time[i]>'9') return -1;
    const int month=(time[5]-'0')*10+time[6]-'0',day=(time[8]-'0')*10+time[9]-'0';
    constexpr int start[]={0,31,59,90,120,151,181,212,243,273,304,334,365};
    const int year=(time[0]-'0')*1000+(time[1]-'0')*100+(time[2]-'0')*10+time[3]-'0';
    const bool leap=year%4==0 && (year%100!=0 || year%400==0);
    if(!year || month<1 || month>12 || day<1 || day>start[month]-start[month-1]+(month==2 && leap)) return -1;
    // Keep the same seasonal phase from March onward in both kinds of year.
    return std::min(start[month]-1,start[month-1]+day-1);
}
inline bool parseWeather(const char* body, Weather& result) {
    std::unique_ptr<cJSON,decltype(&cJSON_Delete)> root(cJSON_ParseWithOpts(body,nullptr,true),cJSON_Delete);
    auto now=cJSON_GetObjectItemCaseSensitive(root.get(),"current");
    auto temp=cJSON_GetObjectItemCaseSensitive(now,"temperature_2m");
    auto day=cJSON_GetObjectItemCaseSensitive(now,"is_day");
    auto code=cJSON_GetObjectItemCaseSensitive(now,"weather_code");
    if (!cJSON_IsNumber(temp) || !cJSON_IsNumber(day) || !cJSON_IsNumber(code) ||
        !std::isfinite(temp->valuedouble) || temp->valuedouble < -90 || temp->valuedouble>65 ||
        (day->valuedouble!=0 && day->valuedouble!=1) || code->valuedouble!=code->valueint) return false;
    auto sky=interpret(code->valueint);
    if (sky==Sky::Unknown) return false;
    result={sky,int(std::lround(temp->valuedouble*10)),day->valueint!=0};
    result.yearDay=dayOfForecast(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(now,"time")));
    const auto units=cJSON_GetObjectItemCaseSensitive(root.get(),"current_units");
    auto reading=[&](const char* key,const char* unit,float limit) {
        const auto value=cJSON_GetObjectItemCaseSensitive(now,key);
        const char* reported=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(units,key));
        if(!reported || std::strcmp(reported,unit)!=0 || !cJSON_IsNumber(value) ||
           !std::isfinite(value->valuedouble) || value->valuedouble<0 || value->valuedouble>limit) return -1.f;
        return static_cast<float>(value->valuedouble);
    };
    result.wind.speed=reading("wind_speed_10m","m/s",150);
    result.wind.gust=reading("wind_gusts_10m","m/s",150);
    result.wind.from=int(std::lround(reading("wind_direction_10m","°",360)));
    return true;
}
}
