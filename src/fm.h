// The FM chip's working state as the RSP holds it, and the words that change it.
// Lanes 0-5 of each vector are the six channels; the four groups are the operators in the
// order the chip works through them: S1, S3, S2, S4.
#ifndef FM_H
#define FM_H
#define FM_PH_HI   0x000    // [4][8] phase (20 bits) << 10, upper half
#define FM_PH_LO   0x040
#define FM_INC_HI  0x080    // [4][8] step per sample << 10
#define FM_INC_LO  0x0C0
#define FM_LEVEL   0x100    // [4][8] envelope, 0 loud - 0x3ff silent
#define FM_TL      0x140    // [4][8] total level << 3, plus tremolo
#define FM_ENV     0x180    // [4][8] min(level + tl, 0x3ff) << 2, made from the two above
#define FM_ATT     0x1C0    // [4][8] 0xffff while in attack
#define FM_OUT1    0x200    // [2][8] S1's last two results
#define FM_OUT2    0x220    // [8] S2's last result
#define FM_FB      0x230    // [8] feedback as a factor
#define FM_M3_1    0x240    // [8] masks: which result goes into which operator
#define FM_M3_2    0x250
#define FM_M2_1    0x260
#define FM_M4_1    0x270
#define FM_M4_2    0x280
#define FM_M4_3    0x290
#define FM_C1      0x2A0    // [8] masks: which operators are heard
#define FM_C3      0x2B0
#define FM_C2      0x2C0
#define FM_PANL    0x2D0
#define FM_PANR    0x2E0
#define FM_DACEN   0x2F0    // [8] lane 5: channel 6 plays samples
#define FM_RATE    0x300    // [4][8] bytes per state: attack, decay, sustain, release (state << 5 | group << 3 | lane)
#define FM_CUR     0x380    // [32] bytes: rate in use
#define FM_STATE   0x3A0    // [32] bytes
#define FM_SL      0x3C0    // [32] bytes: sustain level >> 4
#define FM_EGCNT   0x3E0    // u16 counter, u16 phase of three
#define FM_STATE_SIZE 0x3F0
// commands: address (12 bits) << 16 | value; or one of these
#define FMC_BYTE   0x10000000u  // write a byte
#define FMC_RELOAD 0x20000000u  // operator (low bits): use the rate of its state again
#define FMC_RUN    0x40000000u  // make this many samples
#define FMC_END    0x80000000u
#define FM_CMDS 8192
#define FM_LISTS   0xE00    // where the RSP finds, as it starts: the lists of the PSG and the DAC, their first values, how many samples (0: P_DAC has all of it)
#endif
