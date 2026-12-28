#pragma once

extern uint8_t memory[ 65536 ];

struct MOS_6502
{
    // emulator API

    uint64_t emulate( uint16_t maxcycles );             // execute up to about maxcycles
    void trace_instructions( bool trace );              // enable/disable tracing each instruction
    void trace_state( void );                           // trace the registers
    const char * render_operation( uint16_t address );  // return a string with the disassembled instruction at address
    void end_emulation( void );                         // the emulator returns at the start of the next instruction
    void soft_reset() { resetStep=1; jammed=false; }           // request reset at the next CPU boundary

    uint8_t a;
    uint8_t x;
    uint8_t y;
    uint8_t sp;   // 0x01 is the implicit high byte
    uint16_t pc;
    uint8_t pf;   // NV-BDIZC. State is tracked in bools below and only updated for pf and php

    bool fNegative, fOverflow, fUnused, fDecimal, fInterruptDisable, fZero, fCarry;

    // CLI, SEI and PLP update I after the interrupt polling point.
    bool polledIRQ=false, deferVicIRQ=false;
    bool oldMask=false, useOldMask=false, deferTimerIRQ=false;
    bool jammed=false;
    bool nmiPending=false;
    void power_on() {
        sp=0;
        pc=0;
        soft_reset();
        emulate(1); // complete reset before exposing the first instruction
    }

    const char * render_flags()
    {
        static char ac[ 10 ] = {0};
        size_t next = 0;
        ac[ next++ ] = fNegative ? 'N' : 'n';
        ac[ next++ ] = fOverflow ? 'V' : 'v';
        ac[ next++ ] = fDecimal ? 'D' : 'd';
        ac[ next++ ] = fInterruptDisable ? 'I' : 'i';
        ac[ next++ ] = fZero ? 'Z' : 'z';
        ac[ next++ ] = fCarry ? 'C' : 'c';
        ac[ next ] = 0;

        return ac;
    } //render_flags

  private:
    void interruptEntry(unsigned& cycles,bool software,bool nmi);
    uint8_t resetStep=0, resetLow=0;
    void resetEntry(unsigned& cycles);
    void undocumented(uint8_t op,unsigned& cycles);
    void op_pop_pf( void );
    void op_bit( uint8_t val );
    void op_math( uint8_t math, uint8_t rhs );
    void op_bcd_math( uint8_t math, uint8_t rhs );
    uint8_t op_rotate( uint8_t rotate, uint8_t val );
    void op_cmp( uint8_t lhs, uint8_t rhs );
    void op_php(bool software=true);

    void set_nz( uint8_t val )
    {
         fNegative = ( 0 != ( val & 0x80 ) );
         fZero = ( 0 == val );
    } //set_nz
};

extern MOS_6502 cpu;

// callbacks into hosting app

extern bool c64_service(uint16_t pc); // yield to the host when waiting for keyboard input
extern void mos6502_hard_exit( const char * perror, uint8_t val ); // called when the emulator executes invalid instructions
