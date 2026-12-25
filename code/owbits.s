; ---------------------------------------------------------------------------
; owbits.s
; ---------------------------------------------------------------------------
;
; Time-critical part of the 1-Wire driver, for a 1MHz 65C02 (1 cycle = 1us).
;
; This is in assembly because a C function call between two port writes
; already takes longer than the 15us allowed for a write-1/read low pulse.
; Interrupts are masked wherever an ISR (~85us) could break the timing,
; never for longer than about 80us at a time.
;
; PA3 drives the bus through an inverting 7406: 1 = pull low, 0 = release.
; PB2 senses the bus directly. _porta_shadow always holds the "released"
; state, so it is only read here, never modified.
;
; _delay_16us(n) takes 16*n + 13 cycles including the JSR. It destroys A
; and X, but keeps Y.

.import   _porta_shadow, _delay_16us
.export   _ow_reset, _ow_write_bit, _ow_read_bit

PA_8255 = $6600
PB_8255 = $6601
OW_OUT  = $08                      ; PA3 - bus driver
OW_IN   = $04                      ; PB2 - bus sense

.segment  "CODE"

; Load the port values: Y = bus released, A = bus low
.macro    ow_prepare
           LDA _porta_shadow
           AND #<~OW_OUT
           TAY
           ORA #OW_OUT
.endmacro

; ---------------------------------------------------------------------------
; uint8_t ow_reset(void) - returns 1 if a device answered, 0 otherwise

_ow_reset:
           ow_prepare
           STA PA_8255             ; Bus low
           LDA #30
           JSR _delay_16us         ; Longer pulse (IRQ) is harmless here
           PHP
           SEI
           STY PA_8255             ; Release after ~500us (min. 480us)
           LDA #3                  ; 2
           JSR _delay_16us         ; 61
           NOP                     ; 2
           LDA PB_8255             ; 4 - sample 69us after release. Presence
                                   ;     is guaranteed between 60 and 75us
           PLP
           AND #OW_IN
           EOR #OW_IN              ; Bus low means device is present
           BEQ ow_reset_end
           LDA #1
ow_reset_end:
           PHA
           LDA #26
           JSR _delay_16us         ; Rest of the 480us presence window
           PLA
           LDX #0
           RTS

; ---------------------------------------------------------------------------
; void ow_write_bit(uint8_t bit)

_ow_write_bit:
           TAX
           BEQ ow_write_0

           ow_prepare
           PHP
           SEI
           STA PA_8255             ; Bus low
           STY PA_8255             ; 4 - release after 4us (1-15us allowed)
           PLP
           LDA #4
           JMP _delay_16us         ; Rest of the slot

ow_write_0:
           ow_prepare
           PHP
           SEI
           STA PA_8255             ; Bus low
           LDA #3                  ; 2
           JSR _delay_16us         ; 61
           STY PA_8255             ; 4 - release after 67us (60-120us allowed)
           PLP
           LDA #1
           JMP _delay_16us         ; Recovery

; ---------------------------------------------------------------------------
; uint8_t ow_read_bit(void)

_ow_read_bit:
           ow_prepare
           PHP
           SEI
           STA PA_8255             ; Bus low
           STY PA_8255             ; 4 - release after 4us
           NOP                     ; 2 - let the pull-up raise the bus
           NOP                     ; 2
           LDA PB_8255             ; 4 - sample 12us after the falling edge,
                                   ;     data is valid for 15us
           PLP
           AND #OW_IN
           BEQ ow_read_end
           LDA #1
ow_read_end:
           PHA
           LDA #4
           JSR _delay_16us         ; Rest of the slot
           PLA
           LDX #0
           RTS
