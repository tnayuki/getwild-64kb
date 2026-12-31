// Integer arithmetic decoder for this demo's artwork.inc only.
// Equivalent to artStream in artwork.h. The C implementation remains
// the reference decoder. Win64 ABI, baseline x86-64 + SSE2.
.intel_syntax noprefix
.text
#ifdef __APPLE__
.globl _decodeArt
_decodeArt:
#else
.globl decodeArt
.seh_proc decodeArt
decodeArt:
#endif
    push rbx
#ifndef __APPLE__
    .seh_pushreg rbx
#endif
    push rbp
#ifndef __APPLE__
    .seh_pushreg rbp
#endif
    push rdi
#ifndef __APPLE__
    .seh_pushreg rdi
#endif
    push rsi
#ifndef __APPLE__
    .seh_pushreg rsi
#endif
    push r12
#ifndef __APPLE__
    .seh_pushreg r12
#endif
    push r13
#ifndef __APPLE__
    .seh_pushreg r13
#endif
    push r14
#ifndef __APPLE__
    .seh_pushreg r14
#endif
    push r15
#ifndef __APPLE__
    .seh_pushreg r15
#endif
    sub rsp,760
#ifndef __APPLE__
    .seh_stackalloc 760
    .seh_endprologue
#endif
    // Slot pointers (48*8), hashes (48*4), 49 int16 features with
    // 6 spare bytes, 4 row pointers, then the range decoder state.
    lea rsi,[rsp+384]
    lea rbp,[rsi+296]
    mov r15,rcx
    lea r14,[rcx+0x64d980]
    mov rdi,r14
    xor r13d,r13d
    mov eax,[rdx]
    bswap eax
    mov [rbp+64],eax
    xor eax,eax
    add rdx,4
    mov [rbp+32],rdx
    mov [rbp+40],r8
    mov [rbp+48],r9
    mov [rbp+56],eax
    or dword ptr [rbp+60],-1
    mov [rsi],eax
    mov [rbp-8],rax

.Lbyte:
    // Contexts 1..6, 7..17 and the two coarse groups of 15.
    xor ecx,ecx
    xor eax,eax
    mov rdx,rdi
.Lhash:
    dec rdx
    movzx ebx,byte ptr [rdx]
    imul eax,eax,883
    lea eax,[rax+rbx+263]
    inc ecx
    mov [rsi+rcx*4],eax
    cmp ecx,6
    jb .Lhash
    mov eax,2057300
    lea rdx,[rdi-1]
.Lsparse:
    dec rdx
    movzx ebx,byte ptr [rdx]
    add ebx,eax
    mov [rsi+rcx*4+4],ebx
    add eax,20573
    inc ecx
    cmp ecx,17
    jb .Lsparse
    mov rdx,rdi
    mov ebx,514
    mov r8d,2056
.Lbins:
    dec rdx
    movzx eax,byte ptr [rdx]
    mov r9d,eax
    shr r9d,3
    imul ebx,ebx,883
    add ebx,r9d
    cmp eax,8
    jae .Lbinhigh
    sub eax,-128
    jmp .Lbinstore
.Lbinhigh:
    shr eax,6
    add eax,8
.Lbinstore:
    imul r8d,r8d,883
    add r8d,eax
    inc ecx
    mov [rsi+rcx*4],ebx
    mov [rsi+rcx*4+60],r8d
    cmp ecx,32
    jb .Lbins
    // The match table immediately precedes the output and 16-byte guard.
    imul edx,[rsi+24],-1640531527
    shr edx,16
    mov eax,edi
    sub eax,r14d
    mov ecx,[r14+rdx*4-262160]
    mov [r14+rdx*4-262160],eax
    test r13d,r13d
    jnz .Lnode
    lea r12,[r14+rcx]
    neg rcx
    xor eax,eax
.Lmatch:
    cmp rax,rcx
    je .Lnode
    cmp eax,-256
    je .Lnode
    dec rax
    mov dl,[rdi+rax]
    cmp dl,[r12+rax]
    jne .Lnode
    inc r13d
    jmp .Lmatch
.Lnode:
    xor ebx,ebx
    inc ebx
    mov dword ptr [rbp+68],7

.Lbit:
    xor r8d,r8d
    xor r9d,r9d
.Lfeatures:
    imul eax,[rsi+r8*4],883
    add eax,ebx
    imul eax,eax,-1640531527
    mov edx,eax
    shr eax,11
    lea rax,[rax+rax*2]
    add rax,r15
    mov [rsp+r8*8],rax
    cmp [rax+2],dl
    je .Ltag
    and word ptr [rax],0
    mov [rax+2],dl
.Ltag:
    cmp r8d,7
    jae .Lcounts
    cmp word ptr [rax],0
    cmovne r9d,r8d
.Lcounts:
    movzx edx,byte ptr [rax+1]
    movzx r11d,byte ptr [rax]
    lea eax,[rdx+rdx+1]
    call .Llog
    mov r10d,eax
    lea eax,[r11+r11+1]
    call .Llog
    sub r10d,eax
    mov eax,r10d
    test edx,edx
    je .Lfeature
    test r11d,r11d
    je .Lfeature
    lea eax,[rax+rax*2]
    cdq
    and edx,3
    add eax,edx
    sar eax,2
.Lfeature:
    mov [rbp+r8*2-104],ax
    inc r8d
    cmp r8d,48
    jb .Lfeatures

    movzx eax,byte ptr [r12]
    mov ecx,[rbp+68]
    shr eax,cl
    and eax,1
    mov [rbp+72],eax
    lea edx,[rax+rax-1]
    mov eax,r13d
    test eax,eax
    je .Lputrun
    call .Llog
    imul eax,edx
.Lputrun:
    mov [rbp-8],ax
    and dword ptr [rbp],0
    mov [rbp+8],ebx
    movzx eax,byte ptr [rdi-1]
    inc ah
    mov [rbp+16],eax
    mov ecx,[rbp+68]
    lea eax,[rcx+r9*8+512]
    mov [rbp+24],eax
    xor ecx,ecx
.Lrows:
    imul eax,[rbp+rcx*8],98
    lea rax,[r15+rax+0x600000]
    mov [rbp+rcx*8],rax
    inc ecx
    cmp ecx,4
    jb .Lrows

    // Sum four int16 weights before the multiply. The product fits
    // 32 bits. Accumulate in 64 bits, exactly as in the portable code.
    movsx r10,word ptr [rbp-104]
    shl r10,11
    xor edx,edx
.Ldot:
    xor eax,eax
    xor ecx,ecx
.Lcolumn:
    mov r9,[rbp+rcx*8]
    movsx r9d,word ptr [r9+rdx*2]
    add eax,r9d
    inc ecx
    cmp ecx,4
    jb .Lcolumn
    movsx ecx,word ptr [rbp+rdx*2-104]
    imul eax,ecx
    cdqe
    add r10,rax
    inc edx
    cmp edx,49
    jb .Ldot
    sar r10,12

    // Inverse log-odds, followed by the unsigned 64/32 range split.
    mov eax,r10d
    cdq
    xor eax,edx
    sub eax,edx
    mov ecx,3072
    cmp eax,ecx
    cmova eax,ecx
    movzx ecx,ah
    movzx eax,al
    inc ah
    shl eax,cl
    lea ecx,[rax+256]
    mov eax,1048576
    xor edx,edx
    div ecx
    test r10d,r10d
    jle .Lp
    neg eax
    add eax,4096
.Lp:
    mov r10d,eax
    mov ecx,4098
    mov eax,ecx
    dec eax
    sub eax,r10d
    mov edx,[rbp+60]
    sub edx,[rbp+56]
    mul edx
    div ecx
    add eax,[rbp+56]
    xor r8d,r8d
    cmp [rbp+64],eax
    jbe .Lzero
    inc eax
    mov [rbp+56],eax
    inc r8d
    jmp .Lnorm
.Lzero:
    mov [rbp+60],eax
.Lnorm:
    mov rcx,[rbp+32]
.Lagain:
    mov al,[rbp+59]
    cmp al,[rbp+63]
    jne .Ltrain
    cmp rcx,[rbp+40]
    je .Lerror
    shl dword ptr [rbp+56],8
    shl dword ptr [rbp+60],8
    or byte ptr [rbp+60],-1
    shl dword ptr [rbp+64],8
    mov al,[rcx]
    inc rcx
    mov [rbp+64],al
    jmp .Lagain

.Ltrain:
    mov [rbp+32],rcx
    mov edx,r8d
    shl edx,12
    sub edx,r10d
    xor r9d,r9d
.Lupdate:
    movsx eax,word ptr [rbp+r9*2-104]
    imul eax,edx
    add eax,65536
    sar eax,17
    mov [rbp+r9*2-104],ax
    inc r9d
    cmp r9d,49
    jb .Lupdate
    // 48 packed predictors and the scalar run predictor.
    xor ecx,ecx
.Lrow:
    mov rdx,[rbp+rcx*8]
    xor eax,eax
.Lsat:
    movdqu xmm0,[rdx+rax]
    paddsw xmm0,[rbp+rax-104]
    movdqu [rdx+rax],xmm0
    add eax,16
    cmp eax,96
    jb .Lsat
    // Only the low word updates predictor 49. The three higher words
    // add zero, preserving adjacent model storage even in the last row.
    movq xmm0,[rdx+96]
    movq xmm1,[rbp-8]
    paddsw xmm0,xmm1
    movq [rdx+96],xmm0
    inc ecx
    cmp ecx,4
    jb .Lrow
    mov r9d,r8d
    xor r9d,1
    xor ecx,ecx
.Ladjust:
    mov rdx,[rsp+rcx*8]
    inc byte ptr [rdx+r8]
    mov al,[rdx+r9]
    cmp al,2
    jbe .Lhalve
    sub al,2
    shr al,3
    add al,2
    mov [rdx+r9],al
.Lhalve:
    mov ax,[rdx]
    add al,ah
    cmp al,24
    jbe .Lnext
    movzx eax,word ptr [rdx]
    add eax,257
    shr eax,1
    and eax,0x7f7f
    mov [rdx],ax
.Lnext:
    inc ecx
    cmp ecx,48
    jb .Ladjust
    cmp r8d,[rbp+72]
    je .Lcorrect
    xor r13d,r13d
.Lcorrect:
    lea ebx,[r8+rbx*2]
    dec dword ptr [rbp+68]
    jns .Lbit
    mov [rdi],bl
    inc rdi
    test r13d,r13d
    je .Lnextbyte
    inc r12
    inc r13d
.Lnextbyte:
    cmp rdi,[rbp+48]
    jb .Lbyte
    mov rcx,[rbp+32]
    cmp rcx,[rbp+40]
    jne .Lerror
    mov eax,[rbp+64]
    cmp eax,[rbp+56]
    jne .Lerror
    xor eax,eax
    inc eax
    jmp .Ldone
.Lerror:
    xor eax,eax
.Ldone:
    add rsp,760
    pop r15
    pop r14
    pop r13
    pop r12
    pop rsi
    pop rdi
    pop rbp
    pop rbx
    ret
#ifndef __APPLE__
.seh_endproc
#endif
// Local leaf helper, positive input in EAX. Only EAX and ECX change.
.Llog:
    bsr ecx,eax
    shl eax,8
    shr eax,cl
    shl ecx,8
    add eax,ecx
    ret
