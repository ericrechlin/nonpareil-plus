;/***********************************************************************************/
;/* function:   BootLoader lädt ein neues Programm in das Flash Memory              */
;/*---------------------------------------------------------------------------------*/
;/*---------------------------------------------------------------------------------*/
;/* purpose:    Dieser Programmteil wird nach Programmstart angesprungen und prüft  */
;/* ob ein break an der seriellen Schnittstelle anliegt                             */
;/* wenn ja, wird auf ein update gewartet                                           */
;/* Die Baudrate ist fest auf 115200 Baud eingestellt.                              */
;/*---------------------------------------------------------------------------------*/
;/* history:    29-dez-14, V1.00, BE(PANAMATIK), adaption for PIC16F1518 ACT        */
;/*             31-jan-15, V1.00, BE(PANAMATIK), decryption                         */
;/*             05-jun-15, V1.04, BE(PANAMATIK), reserved boot area, version number */
;/*             21-oct-17, V1.11, BE(PANAMATIK), adaptiert für PIC16F1519 HPLP      */
;/*             19-may-19, V1.12, BE(PANAMATIK), removed dedryption, added Start App*/
;/*             08-nov-19, V1.13, BE(PANAMATIK), added SPICE LP  hardware           */
;/***********************************************************************************/
#include "pic16f1519.inc"
#include "version.h"

; Es werden immer Blöcke von PACKETSIZE+3 byte Daten empfangen
; Jeder Block beginnt mit : Semicolon, bytes vor dem Semicolon werden übergangen
; nach semicolon folgt 2 byte adresse 0x0000-0x3FE0 (als MSB LSB), dann 64 byte Daten (32 flash words), danach 1 byte Checksumme
; Adressen von 0000-00FF werden übersprungen, damit der Bootlader nicht überschrieben wird.
; Adresse 0xFFxx sind Header Daten gefolgt von Dateikennung
; Adresse 0x00FE ist Start Application 

processor	16F1519 

; Variables
RXBYTE		equ	0x20 ; // received byte
CHKSUM		equ 0x21 ; // checksum accumulator
COUNTER		equ	0x22 ; // received byte counter
COUNTER1	equ	0x23 ; // general counter
COUNTER2	equ	0x24 ; // general counter
BLINKCNT1	equ	0x23 ; // LED blink counter
BLINKCNT2	equ	0x24 ; // LED blink counter
DATA_BUFF	equ 0x30 ; // start of receive buffer

; defines

global	_StartOfLine

PACKETSIZE	equ	0x40 ; // 64 bytes/32 words) + address + checksum

; The bootloader must reside in Adress 0x000-0x00ff

   	psect	bootarea1,global, abs, ovrld,reloc=16,class=CODE,merge=1,delta=2
	ORG 0002h  ; reserved boot area 0000-00ff
	dw	0113h  ; Bootlader Version 1.13 and prevent C compiler from using this location
#ifdef SPICE
	dw	1
#else
	dw	0
#endif

	psect	init,class=CODE,delta=2

; this entry point will be located at 0x000A directly behind start code in psect init

Bootloader:

	BANKSEL	(PORTA) 		; bank 0, BSR is 0 after Reset, but could be startcode before
	movlw	0FFH
	movwf	PORTA           ; rows 1-6 high
	clrf	PORTB
	clrf	PORTC
	clrf	PORTD           ; 8 segements not selected
    movlw   3
	movwf	PORTE           ; CE1,CE2 high GPS disable
	BANKSEL	(OSCCON)          ; bank 1, same as TRISA-E 
	movlw	7AH               ; internal OSC 16 MHz, necessary for 115200 Baud
	movwf	BANKMASK(OSCCON)
#ifdef SPICE
	movlw	0AH              ; SPICE RA3 PRGM/RUN input RA1 ONOFF input
#else
	movlw	18H              ; RB0-7 input
#endif
	movwf	BANKMASK(TRISA)   ; RA0-7 output
	movlw	0FFH              ; RB0-7 input 
	movwf	BANKMASK(TRISB)
	movlw	091H              ; all output except RX, SDO, CLKOUT
	movwf	BANKMASK(TRISC)
    clrf	BANKMASK(TRISD)   ; all output, 8 segments a-g d.p.
    clrf	BANKMASK(TRISE)   ; all output row 7-9
	movlw	05H
	movwf	BANKMASK(OPTION_REG) ; TMR0 internal clock FOSC/4, Prescaler assigned to Timer, rate 1:64, pull ups enabled
	BANKSEL	(ANSELB)
	clrf	BANKMASK(ANSELB); // all digital inputs
	clrf	BANKMASK(ANSELC); // all digital inputs, RX

	BANKSEL(COUNTER)
	clrf	COUNTER
	clrf	COUNTER1 ; longer wait time after power Up 65ms for GPS and USB/Converter

WaitStart:
	decf	COUNTER ; wait until RX is high by weak pullup 256*4*250ns = 256 us
	btfss   3,2
	goto 	WaitStart
	decf	COUNTER1 ; wait until RX is high by weak pullup 256*4*250ns = 256*256=65,5 ms
	btfss   3,2
	goto 	WaitStart
	btfsc	PORTC,7 ; // if(!PORTCbits.RC7) // receiving BREAK ?
	goto	0100h ;   // no, jump to application reset vector if RX is high
	
; RX is low, wait until RX goes high
; WaitBreak:
;	btfss	PORTC,7 ; // while(!PORTCbits.RC7) // wait for end of break
;	goto	WaitBreak
;	nop
	
InitUart:
	BANKSEL(TXSTA)
	movlw	24h ;	TXSTA=0x24;   // 8-bit Transmission, Transmit enabled, asynchronous mode,BRGH=1 High Speed
	movwf	BANKMASK(TXSTA)
	movlw	08h ; BAUDCON=0x08; // BRG16=1
	movwf	BANKMASK(BAUDCON)
	movlw	23h-1 ; SPBRG=35-1;   // 115200 Baud 16 MHz BRG16=1 BRGH=1  SPBRG=16MHz/4/Baudrate-1 rounded up
	movwf	BANKMASK(SP1BRGL)
	movlw	80h ; 	RCSTA=0x90;   // serialPort enabled,8-bit receiption, enable continous receive, CREN=1
	movwf	BANKMASK(RCSTA)
	movf	BANKMASK(RCREG) ; clear RCIF
	bsf		BANKMASK(RCSTA),4

_StartOfLine:
    movlb   0   ; can be jumped from C code
    bcf     INTCON,7 ; GIE=0 
	clrf	PORTD           ; 8 segements not selected

StartOfLine:
	call	RdRS232 ; Get the data wait for : semicolon
	movf	RXBYTE,w
	xorlw	3ah       ;  Check for : start of Line character
	btfss	3,2  ; bz
	goto	StartOfLine ; Otherwise go back for another character

; semicolon received
	movlw	20h
	BANKSEL	(LATB)
	xorwf	BANKMASK(LATB)

	BANKSEL	(0)
	movlw	low DATA_BUFF ; Point to the buffer
	movwf	FSR0L
	clrf	FSR0H
	clrf	CHKSUM ; Reset checksum
	clrf	COUNTER ; Reset buffer count
GetNextDat:

	call	RdRS232 ; Get the data
	addwf	CHKSUM ; Get sum
	MOVWI	FSR0++  ; Store into buffer
	incf	COUNTER
	movlw	PACKETSIZE+3
	xorwf	COUNTER,w
	btfss	3,2 ;
	goto	GetNextDat

; 2 address bytes, 64 Data bytes, 1 bytes checksum received

CheckSum:
	movf	CHKSUM,w ; Checksum test, must be 0
	btfss	3,2 ; bnz
	goto	SendNack ; wrong checksum

	comf	DATA_BUFF,w ; address 0xFF ? receive Header
	btfss	3,2
	goto 	Check1	

// Header data received, contains 32-bit Dateikennung, which should be 0 since Bootloader V1.12
	movlw	0
	xorwf	DATA_BUFF+2,w  // LP firmware File tag must be 0x00, previous krypto value was 31415 0x00007ab7  "b7 7a 00 00"
	btfss	3,2
	goto 	SendNack
	goto 	SendAck	

Check1:
	movf	DATA_BUFF,w  ; get Address MSB
	btfss	3,2  		 ; address 0x00xx ?
	goto	WritePage
	movlw	0feh		 ; address 0x00FE ? start Application
	xorwf	DATA_BUFF+1,w
	btfss	3,2
	goto 	WritePage    ; normal adress? 0x0000-0x3FE0 then write flash page

StartAppication:
	goto	0100h ;   // jump to application reset vector

; write 64 bytes into Flash
WritePage:
	movlw	low DATA_BUFF+2 ; Point to data in data buffer 
	movwf	FSR0L
	clrf	FSR0H

	movf	DATA_BUFF,w  ; get Address MSB
	btfsc	3,2  ; address 0x00xx  dont write into bootarea
	goto	SendAck
	
	movlw	low DATA_BUFF+2
	movwf	FSR0L
	 BANKSEL	(DATA_BUFF)
	movf	DATA_BUFF,w  ; get Address MSB
	BANKSEL	(PMADRH)
	movwf	BANKMASK(PMADRH)
	BANKSEL	(DATA_BUFF)
	movf	DATA_BUFF+1,w  ; get Address LSB
	BANKSEL	(PMADRL)
	movwf	BANKMASK(PMADRL)

	call	FlashErase  ; erase page 32 14-bit words = 64 byte buffer
	call	FlashWrite

SendAck:
	movlw	06h ; // Send Ack
	goto	SendByte
SendNack:
	movlw	15h ; // Send Nack
SendByte:	
	BANKSEL(TXREG)
	movwf	BANKMASK(TXREG)
	goto	StartOfLine

; wait for Receive byte while LED blinks
RdRS232:
	BANKSEL(RCSTA)
	btfsc	BANKMASK(RCSTA), 1  ;OERR ; Reset on overrun
	reset
WaitforData:
	clrwdt
	call	ShowDisplay
	BANKSEL(PIR1)
	btfss	PIR1, 5 ; RCIF ; Wait for data from RS232
	goto	WaitforData
ReadData:
	BANKSEL	(RCREG)
	movf	BANKMASK(RCREG), W ; Save the data
	BANKSEL	(RXBYTE)
	movwf	RXBYTE
	return

ShowDisplay:
	BANKSEL	(COUNTER2)
	decf	COUNTER2
	btfss	3,2
	return;

	movlw	low DigitMask ; Point to DigitMask[12]
	addwf	COUNTER1,w
	movwf	FSR1L
	movlw	80h
	movwf	FSR1H
    
	BANKSEL (LATD)
	clrf	BANKMASK(LATD)		; segmente aus vor Umschaltung
	movf	INDF1,w
    BANKSEL (LATA)
	movwf	BANKMASK(LATA)		
	movlw	12
	addwf	FSR1L

	movf	INDF1,w
    BANKSEL (LATD)
	movwf	BANKMASK(LATD)		

	movlw	12
	addwf	FSR1L

	movf	INDF1,w
    BANKSEL (LATE)
	movwf	BANKMASK(LATE)		

	BANKSEL(COUNTER1)
	incf	COUNTER1
	movlw	12
	xorwf	COUNTER1,w  ; w contains 12 for 12 digits
	btfsc	3,2
	clrf	COUNTER1

	return;

;blink:
;    BANKSEL (LATA)
;    incf    BANKMASK(LATA)
;	BANKSEL	(BLINKCNT1)
;	decf	BLINKCNT1
;	btfss	3,2
;	return
;	decf	BLINKCNT2
;	btfss	3,2
;	return
;	movlw	07Fh
;	BANKSEL	(LATD)
;	xorwf	BANKMASK(LATD)
;	return

;// erase one row 64 bytes of flash memory specified by PMADR
FlashErase:
	BANKSEL(PMCON1)
	BCF BANKMASK(PMCON1),6 ; CFGS ; Not configuration space
	BSF BANKMASK(PMCON1),4 ; FREE ; Specify an erase operation
	BSF BANKMASK(PMCON1),2 ; WREN ; Enable writes
	MOVLW 55h ; Start of required sequence to initiate erase
	MOVWF BANKMASK(PMCON2) ; Write 55h
	MOVLW 0AAh ;
	MOVWF BANKMASK(PMCON2) ; Write AAh
	BSF BANKMASK(PMCON1), 1; ,WR ; Set WR bit to begin erase
	NOP ; NOP instructions are forced as processor starts
	NOP ; row erase of program memory.
;
; The processor stalls until the erase process is complete
; after erase processor continues with 3rd instruction
	BCF BANKMASK(PMCON1),2 ; WREN ; Disable writes
	return

FlashWrite:
	BANKSEL(PMCON1)
	BCF BANKMASK(PMCON1),6 ; CFGS ; Not configuration space
	BCF BANKMASK(PMCON1),4 ; FREE ; Write
	BSF BANKMASK(PMCON1),5 ; LWLO ; Only Load Write Latches
	BSF BANKMASK(PMCON1),2 ; WREN ; Enable writes
	
LOOP
	MOVIW FSR0++ ; Load first data byte into lower
	MOVWF BANKMASK(PMDATL)
	MOVIW FSR0++ ; Load second data byte into upper
	MOVWF BANKMASK(PMDATH)
	MOVF BANKMASK(PMADRL),W ; Check if lower bits of address are '00000'
	XORLW 0x1F ; Check if we're on the last of 32 addresses
	ANDLW 0x1F ;
	BTFSC STATUS,2 ; Z ; Exit if last of 32 words,
	GOTO START_WRITE ;
	MOVLW 55h ; Start of required write sequence:
	MOVWF BANKMASK(PMCON2) ; Write 55h
	MOVLW 0AAh ;
	MOVWF BANKMASK(PMCON2) ; Write AAh
	BSF BANKMASK(PMCON1),1 ; WR ; Set WR bit to begin write
	NOP ; NOP instructions are forced as processor loads program memory write latches
	NOP ;
	INCF BANKMASK(PMADRL),F ; Still loading latches Increment address
	GOTO LOOP ; Write next latches

START_WRITE
	BCF BANKMASK(PMCON1),5 ; LWLO ; No more loading latches - Actually start Flash program memory write
	MOVLW 55h ; Start of required write sequence:
	MOVWF BANKMASK(PMCON2) ; Write 55h
	MOVLW 0AAh ;
	MOVWF BANKMASK(PMCON2) ; Write AAh
	BSF BANKMASK(PMCON1),1 ; WR ; Set WR bit to begin write
	NOP ; NOP instructions are forced as processor writes all the program memory write latches simultaneously
	NOP ; to program memory.
; After NOPs, the processor stalls until the self-write process in complete
; after write processor continues with 3rd instruction
	BCF BANKMASK(PMCON1),2 ; WREN ; Disable writes
	return

#ifdef SPICE
; text Boot 1.13
; DigitMask dw 80h,46h,44h,41h,40h,86h,85h,84h,83h,82h,81h,0c0h
; DigitText dw 00h,0e5h,0e4h,0e4h,0f4h,00h,90h,08h,90h,f2h,00h,00h
; K11 K1 K2 K3 K4 K5 K6 K7 K8 K9 K10 -
; DigitMask dw 80h,50h,40h,50h,40h,0a0h,90h,80h,0b0h,0a0h,90h,0c0h ; LATA
; DigitD    dw 00h,56h,54h,51h,10h,06h,45h,24h,43h,22h,01h,00h ; LATD
; DigitE    dw 00h,06h,06h,06h,06h,00h,01h,00h,01h,06h,00h,00h ; LATE
DigitMask dw 80h,50h,40h,40h,50h,080h,80h,80h,080h,0a0h,80h,0c0h ; LATA
DigitD    dw 00h,56h,54h,51h,10h,06h,45h,24h,43h,42h,01h,00h ; LATD " boot 1.13 "
DigitE    dw 00h,06h,06h,06h,06h,00h,01h,00h,01h,07h,00h,00h ; LATE
#else
DigitMask dw 84h,83h,80h,81h,82h,42h,43h,47h,46h,45h,44h,85h
DigitText dw 00h,7ch,5ch,5ch,78h,00h,06h,80h,06h,4fh,00h,00h ; " boot 1.13  "
DigitE    dw 03h,03h,03h,03h,03h,03h,03h,03h,03h,03h,03h,03h ; /CE1 /CE2 high GPS disable
#endif

	ORG 0100h  ; reserved boot area 0000-00ff

endasm
