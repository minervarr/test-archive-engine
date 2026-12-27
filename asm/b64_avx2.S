/* base64 encode (24 input bytes -> 32 characters per step) and decode (32 characters -> 24 bytes per step), AVX2.
   Same contracts as b64_encode_avx2 / b64_decode_avx2 in x86_avx2.cc. rdi = in, rsi = n, rdx = out, rax = consumed. */
.intel_syntax noprefix
.section .rodata
.balign 32
.Lenc_shuf:
    .byte 1, 0, 2, 1, 4, 3, 5, 4, 7, 6, 8, 7, 10, 9, 11, 10
    .byte 1, 0, 2, 1, 4, 3, 5, 4, 7, 6, 8, 7, 10, 9, 11, 10
.Lenc_lut:
    .byte 71, 252, 252, 252, 252, 252, 252, 252, 252, 252, 252, 237, 240, 65, 0, 0
    .byte 71, 252, 252, 252, 252, 252, 252, 252, 252, 252, 252, 237, 240, 65, 0, 0
.Ldec_lo:
    .byte 21, 17, 17, 17, 17, 17, 17, 17, 17, 17, 19, 26, 27, 27, 27, 26
    .byte 21, 17, 17, 17, 17, 17, 17, 17, 17, 17, 19, 26, 27, 27, 27, 26
.Ldec_hi:
    .byte 16, 16, 1, 2, 4, 8, 4, 8, 16, 16, 16, 16, 16, 16, 16, 16
    .byte 16, 16, 1, 2, 4, 8, 4, 8, 16, 16, 16, 16, 16, 16, 16, 16
.Ldec_roll:
    .byte 0, 16, 19, 4, 191, 191, 185, 185, 0, 0, 0, 0, 0, 0, 0, 0
    .byte 0, 16, 19, 4, 191, 191, 185, 185, 0, 0, 0, 0, 0, 0, 0, 0
.Ldec_compact:
    .byte 2, 1, 0, 6, 5, 4, 10, 9, 8, 14, 13, 12, 255, 255, 255, 255
    .byte 2, 1, 0, 6, 5, 4, 10, 9, 8, 14, 13, 12, 255, 255, 255, 255
.Ldec_perm:
    .long 0, 1, 2, 4, 5, 6, 7, 7
.balign 4
.Lenc_m0:    .long 0x0fc0fc00
.Lenc_mul0:  .long 0x04000040
.Lenc_m1:    .long 0x003f03f0
.Lenc_mul1:  .long 0x01000010
.Ldec_pack1: .long 0x01400140
.Ldec_pack2: .long 0x00011000
.Lb51: .byte 51
.Lb26: .byte 26
.Lb13: .byte 13
.Lb0f: .byte 0x0f
.Lb2f: .byte 0x2f
.text
.globl arcasm_b64_encode_avx2
.type arcasm_b64_encode_avx2, @function
arcasm_b64_encode_avx2:
    xor     eax, eax
    vmovdqa ymm8, [rip + .Lenc_shuf]
    vmovdqa ymm9, [rip + .Lenc_lut]
    vpbroadcastd ymm10, [rip + .Lenc_m0]
    vpbroadcastd ymm11, [rip + .Lenc_mul0]
    vpbroadcastd ymm12, [rip + .Lenc_m1]
    vpbroadcastd ymm13, [rip + .Lenc_mul1]
    vpbroadcastb ymm14, [rip + .Lb51]
    vpbroadcastb ymm15, [rip + .Lb26]
    vpbroadcastb ymm7, [rip + .Lb13]
.Lenc_loop:
    lea     rcx, [rax + 28]
    cmp     rcx, rsi
    ja      .Lenc_done
    vmovdqu xmm0, [rdi + rax]
    vinserti128 ymm0, ymm0, [rdi + rax + 12], 1
    vpshufb ymm0, ymm0, ymm8
    vpand   ymm1, ymm0, ymm10
    vpmulhuw ymm1, ymm1, ymm11
    vpand   ymm2, ymm0, ymm12
    vpmullw ymm2, ymm2, ymm13
    vpor    ymm1, ymm1, ymm2
    vpsubusb ymm3, ymm1, ymm14
    vpcmpgtb ymm4, ymm15, ymm1
    vpand   ymm4, ymm4, ymm7
    vpor    ymm3, ymm3, ymm4
    vpshufb ymm3, ymm9, ymm3
    vpaddb  ymm3, ymm3, ymm1
    vmovdqu [rdx], ymm3
    add     rdx, 32
    add     rax, 24
    jmp     .Lenc_loop
.Lenc_done:
    vzeroupper
    ret
.size arcasm_b64_encode_avx2, .-arcasm_b64_encode_avx2

.globl arcasm_b64_decode_avx2
.type arcasm_b64_decode_avx2, @function
arcasm_b64_decode_avx2:
    xor     eax, eax
    vmovdqa ymm8, [rip + .Ldec_lo]
    vmovdqa ymm9, [rip + .Ldec_hi]
    vmovdqa ymm10, [rip + .Ldec_roll]
    vmovdqa ymm11, [rip + .Ldec_compact]
    vmovdqa ymm12, [rip + .Ldec_perm]
    vpbroadcastb ymm13, [rip + .Lb0f]
    vpbroadcastb ymm14, [rip + .Lb2f]
    vpbroadcastd ymm15, [rip + .Ldec_pack1]
    vpbroadcastd ymm7, [rip + .Ldec_pack2]
.Ldec_loop:
    lea     rcx, [rax + 32]
    cmp     rcx, rsi
    ja      .Ldec_done
    vmovdqu ymm0, [rdi + rax]
    vpsrld  ymm1, ymm0, 4
    vpand   ymm1, ymm1, ymm13
    vpand   ymm2, ymm0, ymm13
    vpshufb ymm2, ymm8, ymm2
    vpshufb ymm3, ymm9, ymm1
    vptest  ymm2, ymm3
    jnz     .Ldec_done
    vpcmpeqb ymm4, ymm0, ymm14
    vpaddb  ymm4, ymm4, ymm1
    vpshufb ymm4, ymm10, ymm4
    vpaddb  ymm0, ymm0, ymm4
    vpmaddubsw ymm0, ymm0, ymm15
    vpmaddwd ymm0, ymm0, ymm7
    vpshufb ymm0, ymm0, ymm11
    vpermd  ymm0, ymm12, ymm0
    vmovdqu [rdx], xmm0
    vextracti128 xmm1, ymm0, 1
    vmovq   [rdx + 16], xmm1
    add     rdx, 24
    mov     rax, rcx
    jmp     .Ldec_loop
.Ldec_done:
    vzeroupper
    ret
.size arcasm_b64_decode_avx2, .-arcasm_b64_decode_avx2
.section .note.GNU-stack,"",@progbits
