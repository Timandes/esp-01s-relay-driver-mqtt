struct station_info {station_info* next;struct {uint32_t addr;} ip;};
static station_info testStation{nullptr,{77}};
inline station_info* wifi_softap_get_station_info(){return &testStation;}
inline void wifi_softap_free_station_info(){}
#define STAILQ_NEXT(entry,field) ((entry)->field)

constexpr uint8_t SOFTAP_MODE=2;
enum AUTH_MODE {AUTH_OPEN=0,AUTH_WPA2_PSK=3};
struct softap_config {uint8_t ssid[32],password[64],ssid_len;AUTH_MODE authmode;};
inline uint8_t wifi_get_opmode(){return WiFi.ap?3:1;}
inline bool wifi_softap_get_config(softap_config* config){
    std::memset(config,0,sizeof(*config));config->ssid_len=WiFi.apName.size();
    std::memcpy(config->ssid,WiFi.apName.data(),WiFi.apName.size());
    std::memcpy(config->password,WiFi.apPassword.data(),WiFi.apPassword.size());
    config->authmode=static_cast<AUTH_MODE>(WiFi.apAuth);return true;
}
