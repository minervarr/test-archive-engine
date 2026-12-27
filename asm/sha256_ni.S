/* SHA-256 block function with the SHA extensions: compresses rdx consecutive 64-byte blocks (rsi) into the state (rdi).
   Same contract as sha256_blocks_ni in x86_sha.cc. state0 = ABEF in xmm1, state1 = CDGH in xmm2, message words in
   xmm3-xmm6, byte-swap mask in xmm7. sha256rnds2 takes its message-plus-constant operand implicitly in xmm0. */
.intel_syntax noprefix
.section .rodata
.balign 64
.Lk256:
    .long 0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5
    .long 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5
    .long 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3
    .long 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174
    .long 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc
    .long 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da
    .long 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7
    .long 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967
    .long 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13
    .long 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85
    .long 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3
    .long 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070
    .long 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5
    .long 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3
    .long 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208
    .long 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
.balign 16
.Lmask256:
    .quad 0x0405060700010203, 0x0c0d0e0f08090a0b
.text
/* one group of four rounds: i, cur, next, previous, with the message schedule (sched) and msg1 (m1) flags */
.macro RND i, cur, nx, pv, sched, m1
  .if \i < 4
    movdqu  \cur, [rsi + 16*\i]
    pshufb  \cur, xmm7
  .endif
    movdqa  xmm0, \cur
    paddd   xmm0, [rax + 16*\i]
    sha256rnds2 xmm2, xmm1, xmm0
  .if \sched
    movdqa  xmm8, \cur
    palignr xmm8, \pv, 4
    paddd   \nx, xmm8
    sha256msg2 \nx, \cur
  .endif
    pshufd  xmm0, xmm0, 0x0e
    sha256rnds2 xmm1, xmm2, xmm0
  .if \m1
    sha256msg1 \pv, \cur
  .endif
.endm
.globl arcasm_sha256_blocks_ni
.type arcasm_sha256_blocks_ni, @function
arcasm_sha256_blocks_ni:
    test    rdx, rdx
    jz      .Lsha256_done
    lea     rax, [rip + .Lk256]
    movdqa  xmm7, [rip + .Lmask256]
    movdqu  xmm11, [rdi]
    movdqu  xmm2, [rdi + 16]
    pshufd  xmm11, xmm11, 0xb1
    pshufd  xmm2, xmm2, 0x1b
    movdqa  xmm1, xmm11
    palignr xmm1, xmm2, 8
    pblendw xmm2, xmm11, 0xf0
.Lsha256_block:
    movdqa  xmm9, xmm1
    movdqa  xmm10, xmm2
    RND 0, xmm3, xmm4, xmm6, 0, 0
    RND 1, xmm4, xmm5, xmm3, 0, 1
    RND 2, xmm5, xmm6, xmm4, 0, 1
    RND 3, xmm6, xmm3, xmm5, 1, 1
    RND 4, xmm3, xmm4, xmm6, 1, 1
    RND 5, xmm4, xmm5, xmm3, 1, 1
    RND 6, xmm5, xmm6, xmm4, 1, 1
    RND 7, xmm6, xmm3, xmm5, 1, 1
    RND 8, xmm3, xmm4, xmm6, 1, 1
    RND 9, xmm4, xmm5, xmm3, 1, 1
    RND 10, xmm5, xmm6, xmm4, 1, 1
    RND 11, xmm6, xmm3, xmm5, 1, 1
    RND 12, xmm3, xmm4, xmm6, 1, 1
    RND 13, xmm4, xmm5, xmm3, 1, 0
    RND 14, xmm5, xmm6, xmm4, 1, 0
    RND 15, xmm6, xmm3, xmm5, 0, 0
    paddd   xmm1, xmm9
    paddd   xmm2, xmm10
    add     rsi, 64
    dec     rdx
    jnz     .Lsha256_block
    pshufd  xmm11, xmm1, 0x1b
    pshufd  xmm2, xmm2, 0xb1
    movdqa  xmm1, xmm11
    pblendw xmm1, xmm2, 0xf0
    palignr xmm2, xmm11, 8
    movdqu  [rdi], xmm1
    movdqu  [rdi + 16], xmm2
.Lsha256_done:
    ret
.size arcasm_sha256_blocks_ni, .-arcasm_sha256_blocks_ni
.section .note.GNU-stack,"",@progbits
