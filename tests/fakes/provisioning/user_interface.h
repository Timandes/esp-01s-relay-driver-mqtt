struct station_info {station_info* next;struct {uint32_t addr;} ip;};
static station_info testStation{nullptr,{77}};
inline station_info* wifi_softap_get_station_info(){return &testStation;}
inline void wifi_softap_free_station_info(){}
#define STAILQ_NEXT(entry,field) ((entry)->field)
