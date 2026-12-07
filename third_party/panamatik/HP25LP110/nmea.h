// NMEAFlags
#define NMEA_CONNECTED      0x01  // data received from module
#define NMEA_AUTOMENU       0x02  // step display automatically for showing all values
#define NMEA_AUTOPOS        0x04 // show Position alternating Latitude,Longitude
#define NMEA_SHOWKNOTS      0x08  // display knots
#define NMEA_FKEY           0x10 // f prefix key detected
#define NMEA_STOKEY         0x20 // STO prefix key detected

void NMEAInit();
void NMEAEnable();
void NMEADisable();
void NMEAShowData();
uint8_t NMEADo();
void NMEADoKeys(uint8_t keyindex);

extern uint8_t NMEAFlags;
