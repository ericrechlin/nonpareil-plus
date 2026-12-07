#define NROFKEYS 36
// keyindex
#define MINUSKEY 10
#define PLUSKEY 11
#define MULKEY 12
#define DIVKEY 13
#define DOTKEY 14
#define RSKEY 15
#define ENTERKEY 16
#define CHSKEY 17
#define EEXKEY 18
#define CLXKEY 19
#define XYKEY 20
#define ROLLKEY 21
#define SIGMAKEY 22
#define SSTKEY 23
#define BSTKEY 24
#define GTOKEY 25
#define STOKEY 26
#define RCLKEY 27
#define FKEY 28
#define GKEY 29
#define HKEY 30
#define ETOXKEY 31

// keypressed flags
#define KP_PRESSED       (1<<0) // signal for key pressed
#define KP_RELEASED      (1<<1) // signal for key released
#define KP_KEYDOWN       (1<<2) // signal key is down
#define KP_KEYUP         (1<<3) // signal key is up for repeat intervals

extern volatile uint8_t keypressed;
extern volatile uint8_t keyrow,keycolumn;
extern volatile uint8_t hpcode;
extern volatile uint8_t prellcnt;
extern volatile uint8_t ColumnCode,lastcolumncode;
extern uint8_t keyindex;
extern uint8_t prefixflags;

void GetColumnCode();
void readkeys();
void CheckPrefixKeys();
uint8_t GetKeyIndex();
uint8_t GetKeyCode(uint8_t rowcode);
uint8_t GetIndexKeyCode(uint8_t index);


