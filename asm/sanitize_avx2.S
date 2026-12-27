/* file-name sanitising, AVX2: 32 bytes per step, invalid characters become underscore; rax = bytes processed.
   Same contract as sanitize_avx2 in x86_avx2.cc, including the final overlapping window when n >= 32.
   rdi = in, rsi = n, rdx = out. */
.intel_syntax noprefix
.section .rodata
.balign 32
.Lsan_lo:
    .byte 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 3, 0, 14, 0, 2, 3
    .byte 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 3, 0, 14, 0, 2, 3
.Lsan_hi:
    .byte 0, 0, 1, 2, 0, 4, 0, 8, 0, 0, 0, 0, 0, 0, 0, 0
    .byte 0, 0, 1, 2, 0, 4, 0, 8, 0, 0, 0, 0, 0, 0, 0, 0
.Lsan_0f: .byte 0x0f
.Lsan_1f: .byte 0x1f
.Lsan_us: .byte 0x5f
.text
/* one 32-byte window at [rdi + \off] -> [rdx + \off] */
.macro SAN off
    vmovdqu ymm0, [rdi + \off]
    vpand   ymm1, ymm0, ymm10
    vpshufb ymm1, ymm8, ymm1
    vpsrld  ymm2, ymm0, 4
    vpand   ymm2, ymm2, ymm10
    vpshufb ymm2, ymm9, ymm2
    vpand   ymm1, ymm1, ymm2
    vpcmpeqb ymm1, ymm1, ymm13
    vpminub ymm3, ymm0, ymm11
    vpcmpeqb ymm3, ymm3, ymm0
    vpandn  ymm1, ymm3, ymm1
    vpblendvb ymm0, ymm12, ymm0, ymm1
    vmovdqu [rdx + \off], ymm0
.endm
.globl arcasm_sanitize_avx2
.type arcasm_sanitize_avx2, @function
arcasm_sanitize_avx2:
    xor     eax, eax
    vmovdqa ymm8, [rip + .Lsan_lo]
    vmovdqa ymm9, [rip + .Lsan_hi]
    vpbroadcastb ymm10, [rip + .Lsan_0f]
    vpbroadcastb ymm11, [rip + .Lsan_1f]
    vpbroadcastb ymm12, [rip + .Lsan_us]
    vpxor   ymm13, ymm13, ymm13
.Lsan_loop:
    lea     rcx, [rax + 32]
    cmp     rcx, rsi
    ja      .Lsan_tail
    SAN     rax
    mov     rax, rcx
    jmp     .Lsan_loop
.Lsan_tail:
    cmp     rax, rsi
    jae     .Lsan_done
    cmp     rsi, 32
    jb      .Lsan_done
    lea     rcx, [rsi - 32]
    SAN     rcx
    mov     rax, rsi
.Lsan_done:
    vzeroupper
    ret
.size arcasm_sanitize_avx2, .-arcasm_sanitize_avx2
.section .note.GNU-stack,"",@progbits
