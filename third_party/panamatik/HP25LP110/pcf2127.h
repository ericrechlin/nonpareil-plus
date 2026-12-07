void RTCInit();
void RTCRead(uint8_t addr, char *buf, uint8_t length);
void RTCWrite(uint8_t addr,char *buf, uint8_t length);
void RTCWriteDate();
void RTCReadDate();
void RTCSetAlarm(uint8_t activate);
extern uint8_t day,month,year;
