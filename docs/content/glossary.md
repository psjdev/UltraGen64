---
description: Technical terms used on this site.
---

# Glossary

| Term | Meaning |
|---|---|
| 68000 | The main CPU of the Genesis, at 7.67 MHz. It runs the game. |
| ares | A multi-system emulator for the PC. All measurements on this site were made with its N64 core. |
| Audio dropout | A short interruption in the sound because the next audio buffer wasn't ready in time, or because buffers piled up and one was discarded. |
| Backdrop | The background colour that shows where no plane or sprite has a pixel. |
| Block | A run of up to 48 instructions that are recompiled together. Also called a basic block. |
| DMA | Direct memory access: a chip copies memory by itself, without the CPU. |
| Dropped frame | A screen refresh at which the previous frame is shown again because the next one wasn't ready. |
| Dynamic recompiler | Converts a program into native code for the CPU it runs on. Also called a dynarec or JIT. |
| FM | Frequency modulation: one wave modulates another. It is how the YM2612 makes its sound. |
| Horizontal interrupt | An interrupt from the video chip at a chosen line, often used to change colours or scrolling there. Also called a line interrupt or H-Int. |
| Idle loop | A loop in which the game only waits, for example for the next vertical blank. |
| Interpreter | Runs a program for another CPU by decoding one instruction at a time. |
| Operator | One of the four sine wave generators that make up an FM channel. |
| Plane | One of the two scrolling backgrounds, made of 8 × 8 pixel tiles. |
| Priority | A bit in each tile and sprite that decides which one is drawn in front. |
| PSG | The Genesis' second sound chip: three square waves and noise. |
| RDP | The N64's rasteriser. It fills and textures rectangles and triangles. |
| RSP | The N64's vector processor. It runs its own programs, called microcode. |
| Skipped frame | A frame that the emulator doesn't draw, in order to catch up. The game's logic still runs. |
| TLB | The table in which the N64's CPU looks up which physical memory belongs to an address. |
| VDP | The video chip of the Genesis. |
| Vertical blank | The time between two frames, when games can write to video memory at full speed. |
| VR4300 | The CPU of the N64, at 93.75 MHz. |
| Window | An area of the screen where plane A is replaced by a layer that doesn't scroll. |
| Z80 | The second CPU of the Genesis, at 3.58 MHz. It usually runs the sound driver. |
