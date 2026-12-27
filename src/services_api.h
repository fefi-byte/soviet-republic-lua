// services_api.h - service vehicles (service_* in Lua) come from another plugin, which offers this table with host->provide(SERVICE_NAME, 1, &table) in
// its TsmPluginInit. Its file name has to come before LuaApiWaR in the alphabet: the loader starts the plugins in that order. W&R++ New Industry brings one.
#pragma once
#define SERVICE_NAME "service_vehicles"
typedef struct {
    unsigned size;                                                       // sizeof(ServiceApi)
    int  (*reg)(const char* suffix);                                     // building types ending like this are service offices
    int  (*job)(unsigned char* office, unsigned char* target, const char** res, const float* amount, int n, int workers, const char** why);     // id, 0 = refused
    int  (*state)(int id, float* delivered, unsigned char** office, unsigned char** target);
    int  (*is_office)(unsigned char* building);
    int  (*running)(unsigned char* office);
    void (*tick)(void* world);                                           // every world tick
    int  (*dump)(unsigned char* office, char* out, int cap);
    void (*research_loaded)(void);                                       // the game has read research.ini
    unsigned long long* caller_r13;                                      // gets r13 of the code that asks the game for a text (0 = not needed)
} ServiceApi;
