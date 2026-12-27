/* hex_encode, AVX2: 16 input bytes -> 32 lowercase hex characters per step; returns the input bytes consumed.
   rdi = in, rsi = n, rdx = out. Same contract as hex_avx2 in x86_avx2.cc. Two steps per iteration, one load each. */
.intel_syntax noprefix
.section .rodata
.balign 32
.Lhexlut:
    .ascii "0123456789abcdef0123456789abcdef"
.text
.globl arcasm_hex_avx2
.type arcasm_hex_avx2, @function
arcasm_hex_avx2:
    xor     eax, eax
    vmovdqa ymm5, [rip + .Lhexlut]
    mov     ecx, 0x0f0f0f0f
    vmovd   xmm4, ecx
    vpbroadcastd ymm4, xmm4
.Lhex_loop2:
    lea     rcx, [rax + 32]
    cmp     rcx, rsi
    ja      .Lhex_one
    vpmovzxbw ymm0, [rdi + rax]
    vpmovzxbw ymm2, [rdi + rax + 16]
    vpsrlw  ymm1, ymm0, 4
    vpsrlw  ymm3, ymm2, 4
    vpsllw  ymm0, ymm0, 8
    vpsllw  ymm2, ymm2, 8
    vpor    ymm0, ymm0, ymm1
    vpor    ymm2, ymm2, ymm3
    vpand   ymm0, ymm0, ymm4
    vpand   ymm2, ymm2, ymm4
    vpshufb ymm0, ymm5, ymm0
    vpshufb ymm2, ymm5, ymm2
    vmovdqu [rdx], ymm0
    vmovdqu [rdx + 32], ymm2
    add     rdx, 64
    mov     rax, rcx
    jmp     .Lhex_loop2
.Lhex_one:
    lea     rcx, [rax + 16]
    cmp     rcx, rsi
    ja      .Lhex_done
    vpmovzxbw ymm0, [rdi + rax]
    vpsrlw  ymm1, ymm0, 4
    vpsllw  ymm0, ymm0, 8
    vpor    ymm0, ymm0, ymm1
    vpand   ymm0, ymm0, ymm4
    vpshufb ymm0, ymm5, ymm0
    vmovdqu [rdx], ymm0
    mov     rax, rcx
.Lhex_done:
    vzeroupper
    ret
.size arcasm_hex_avx2, .-arcasm_hex_avx2
.section .note.GNU-stack,"",@progbits
