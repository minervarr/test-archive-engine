/* SHA-1 block function with the SHA extensions: compresses rdx consecutive 64-byte blocks (rsi) into the state (rdi).
   Same contract as sha1_blocks_ni in x86_sha.cc. abcd in xmm1, the two alternating e values in xmm2/xmm3, message words
   in xmm4-xmm7, byte-swap mask in xmm8, saved abcd/e0 of the block in xmm9/xmm10. */
.intel_syntax noprefix
.text
.section .rodata
.balign 16
.Lmask1:
    .quad 0x08090a0b0c0d0e0f, 0x0001020304050607
.text
.macro R1 i, ec, eo, mc, mn1, mn2, mn3, imm
  .if \i < 4
    movdqu  \mc, [rsi + 16*\i]
    pshufb  \mc, xmm8
  .endif
  .if \i == 0
    paddd   \ec, \mc
  .else
    sha1nexte \ec, \mc
  .endif
    movdqa  \eo, xmm1
  .if \i >= 3 && \i <= 18
    sha1msg2 \mn1, \mc
  .endif
    sha1rnds4 xmm1, \ec, \imm
  .if \i >= 1 && \i <= 16
    sha1msg1 \mn3, \mc
  .endif
  .if \i >= 2 && \i <= 17
    pxor    \mn2, \mc
  .endif
.endm
.text
.globl arcasm_sha1_blocks_ni
.type arcasm_sha1_blocks_ni, @function
arcasm_sha1_blocks_ni:
    test    rdx, rdx
    jz      .Lsha1_done
    movdqa  xmm8, [rip + .Lmask1]
    movdqu  xmm1, [rdi]
    pshufd  xmm1, xmm1, 0x1b
    movd    xmm2, dword ptr [rdi + 16]
    pslldq  xmm2, 12
.Lsha1_block:
    movdqa  xmm9, xmm1
    movdqa  xmm10, xmm2
    R1 0, xmm2, xmm3, xmm4, xmm5, xmm6, xmm7, 0
    R1 1, xmm3, xmm2, xmm5, xmm6, xmm7, xmm4, 0
    R1 2, xmm2, xmm3, xmm6, xmm7, xmm4, xmm5, 0
    R1 3, xmm3, xmm2, xmm7, xmm4, xmm5, xmm6, 0
    R1 4, xmm2, xmm3, xmm4, xmm5, xmm6, xmm7, 0
    R1 5, xmm3, xmm2, xmm5, xmm6, xmm7, xmm4, 1
    R1 6, xmm2, xmm3, xmm6, xmm7, xmm4, xmm5, 1
    R1 7, xmm3, xmm2, xmm7, xmm4, xmm5, xmm6, 1
    R1 8, xmm2, xmm3, xmm4, xmm5, xmm6, xmm7, 1
    R1 9, xmm3, xmm2, xmm5, xmm6, xmm7, xmm4, 1
    R1 10, xmm2, xmm3, xmm6, xmm7, xmm4, xmm5, 2
    R1 11, xmm3, xmm2, xmm7, xmm4, xmm5, xmm6, 2
    R1 12, xmm2, xmm3, xmm4, xmm5, xmm6, xmm7, 2
    R1 13, xmm3, xmm2, xmm5, xmm6, xmm7, xmm4, 2
    R1 14, xmm2, xmm3, xmm6, xmm7, xmm4, xmm5, 2
    R1 15, xmm3, xmm2, xmm7, xmm4, xmm5, xmm6, 3
    R1 16, xmm2, xmm3, xmm4, xmm5, xmm6, xmm7, 3
    R1 17, xmm3, xmm2, xmm5, xmm6, xmm7, xmm4, 3
    R1 18, xmm2, xmm3, xmm6, xmm7, xmm4, xmm5, 3
    R1 19, xmm3, xmm2, xmm7, xmm4, xmm5, xmm6, 3
    sha1nexte xmm2, xmm10
    paddd   xmm1, xmm9
    add     rsi, 64
    dec     rdx
    jnz     .Lsha1_block
    pshufd  xmm1, xmm1, 0x1b
    movdqu  [rdi], xmm1
    pextrd  dword ptr [rdi + 16], xmm2, 3
.Lsha1_done:
    ret
.size arcasm_sha1_blocks_ni, .-arcasm_sha1_blocks_ni
.section .note.GNU-stack,"",@progbits
