/* base64 with AVX-512 VBMI: encode 48 bytes -> 64 characters per step (vpermb, vpmultishiftqb, vpermb); decode 64
   characters -> 48 bytes per step (vpermi2b table lookup). Same contracts as b64_encode_avx512 / b64_decode_avx512 in
   x86_avx512.cc. rdi = in, rsi = n, rdx = out, rax = consumed. */
.intel_syntax noprefix
.section .rodata
.balign 64
.L5_perm:
    .byte 1, 0, 2, 1, 4, 3, 5, 4, 7, 6, 8, 7, 10, 9, 11, 10
    .byte 13, 12, 14, 13, 16, 15, 17, 16, 19, 18, 20, 19, 22, 21, 23, 22
    .byte 25, 24, 26, 25, 28, 27, 29, 28, 31, 30, 32, 31, 34, 33, 35, 34
    .byte 37, 36, 38, 37, 40, 39, 41, 40, 43, 42, 44, 43, 46, 45, 47, 46
.L5_alpha:
    .byte 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80
    .byte 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 97, 98, 99, 100, 101, 102
    .byte 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118
    .byte 119, 120, 121, 122, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 43, 47
.L5_tab:
    .byte 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128
    .byte 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128
    .byte 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 62, 128, 128, 128, 63
    .byte 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 128, 128, 128, 128, 128, 128
    .byte 128, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14
    .byte 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 128, 128, 128, 128, 128
    .byte 128, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40
    .byte 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 128, 128, 128, 128, 128
.L5_compact:
    .byte 2, 1, 0, 6, 5, 4, 10, 9, 8, 14, 13, 12, 18, 17, 16, 22
    .byte 21, 20, 26, 25, 24, 30, 29, 28, 34, 33, 32, 38, 37, 36, 42, 41
    .byte 40, 46, 45, 44, 50, 49, 48, 54, 53, 52, 58, 57, 56, 62, 61, 60
    .byte 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
.balign 8
.L5_ctrl: .quad 0x3036242A1016040A
.balign 4
.L5_pack1: .long 0x01400140
.L5_pack2: .long 0x00011000
.text
.globl arcasm_b64_encode_avx512
.type arcasm_b64_encode_avx512, @function
arcasm_b64_encode_avx512:
    xor     eax, eax
    mov     rcx, 0x0000FFFFFFFFFFFF
    kmovq   k1, rcx
    vmovdqa64 zmm4, [rip + .L5_perm]
    vmovdqa64 zmm5, [rip + .L5_alpha]
    vpbroadcastq zmm6, [rip + .L5_ctrl]
.L5e_loop:
    lea     rcx, [rax + 48]
    cmp     rcx, rsi
    ja      .L5e_done
    vmovdqu8 zmm0{k1}{z}, [rdi + rax]
    vpermb  zmm0, zmm4, zmm0
    vpmultishiftqb zmm0, zmm6, zmm0
    vpermb  zmm0, zmm0, zmm5
    vmovdqu64 [rdx], zmm0
    add     rdx, 64
    mov     rax, rcx
    jmp     .L5e_loop
.L5e_done:
    vzeroupper
    ret
.size arcasm_b64_encode_avx512, .-arcasm_b64_encode_avx512

.globl arcasm_b64_decode_avx512
.type arcasm_b64_decode_avx512, @function
arcasm_b64_decode_avx512:
    xor     eax, eax
    mov     rcx, 0x0000FFFFFFFFFFFF
    kmovq   k1, rcx
    vmovdqa64 zmm4, [rip + .L5_tab]
    vmovdqa64 zmm5, [rip + .L5_tab + 64]
    vmovdqa64 zmm6, [rip + .L5_compact]
    vpbroadcastd zmm7, [rip + .L5_pack1]
    vpbroadcastd zmm8, [rip + .L5_pack2]
.L5d_loop:
    lea     rcx, [rax + 64]
    cmp     rcx, rsi
    ja      .L5d_done
    vmovdqu64 zmm0, [rdi + rax]
    vmovdqa64 zmm1, zmm0
    vpermi2b zmm1, zmm4, zmm5
    vporq   zmm2, zmm1, zmm0
    vpmovb2m k2, zmm2
    kortestq k2, k2
    jnz     .L5d_done
    vpmaddubsw zmm1, zmm1, zmm7
    vpmaddwd zmm1, zmm1, zmm8
    vpermb  zmm1, zmm6, zmm1
    vmovdqu8 [rdx]{k1}, zmm1
    add     rdx, 48
    mov     rax, rcx
    jmp     .L5d_loop
.L5d_done:
    vzeroupper
    ret
.size arcasm_b64_decode_avx512, .-arcasm_b64_decode_avx512
.section .note.GNU-stack,"",@progbits
