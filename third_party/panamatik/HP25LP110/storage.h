uint8_t RecallRegisters(uint8_t page,uint16_t addr,uint8_t *pt,uint8_t n);
void StoreRegisters(uint8_t page,uint16_t addr,uint8_t *pt,uint8_t n);
uint16_t GetProgramAddr(uint8_t nr);
void WriteProgram(uint8_t nr);
uint8_t ReadProgram(uint8_t nr);
void RecallConstant(uint8_t *pt, uint8_t n);
void StoreConstant(uint8_t *pt, uint8_t n);
uint8_t GetEmptyProgram();
uint8_t GetProgramNr(uint8_t mode);
uint16_t GetPRGMChecksum();
void ShowPRGMChecksum();

extern uint8_t ProgramRegs;
extern uint8_t ProgramOffset;
//extern uint16_t CheckSum;


