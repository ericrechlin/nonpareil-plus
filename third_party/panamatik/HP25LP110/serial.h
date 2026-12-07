void InitUART();
void ReceiveSer(char c);
void WriteSer(uint8_t byte);
char CheckSer();
char ReadSer();

void Writeopcode(uint16_t op);
void WriteStr(const char *str);
void WriteHex8(uint8_t byte);
void WriteHex12(uint16_t byte);
void WriteOct12(uint16_t data);
void Writepc(uint16_t pc,uint16_t op);
void Writeregister(uint8_t reg[],uint8_t size);
void WriteBCDregister(uint8_t reg[],uint8_t size);
void Writeregisters();

#define SERBUFSIZE 16 // must be power of 2

extern volatile char SerBuf[SERBUFSIZE];
extern volatile uint8_t SerInCnt;
extern uint8_t ReceiveTimeout;
