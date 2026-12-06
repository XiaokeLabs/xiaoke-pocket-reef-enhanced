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
