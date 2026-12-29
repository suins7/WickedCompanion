// 不息伴侣新增（非官方，2026-12-30）：自动弹反、自动闪避在游戏模拟里的一小段。
// Added by the unofficial Wicked Companion edition. Same license as the trainer: 100% free, see LICENSE and NOTICE.
//
// 在 CommandProcessingSystem.Update 之前运行，Verified 和 Predicted 两帧都会经过。
// 判断全部在修改器里做（combat_assist.hpp），这里只按帧号写本地玩家这一帧的输入，
// 需要时把主角转向攻击者。写的都是一帧就作废的数据，窗口过期后自动停止，没有要还原的东西。
// Win64: rcx = BridgeCombat*, rdx = Frame*. No relocations, no calls.
.intel_syntax noprefix
.text
.globl NrfwCombatUpdate
.globl NrfwCombatUpdateEnd
NrfwCombatUpdate:
    push rbx
    push rsi
    push rdi
    mov rbx, rcx
    mov rsi, rdx
    mov rdi, [rbx]                      // low: enabled, high: PlayerRef
    test edi, edi
    jz .Lreturn
    shr rdi, 32
    dec edi
    cmp edi, 3
    ja .Lreturn
    // The hero must still be the live entity this request was made for.
    mov eax, [rbx + 8]
    cmp dword ptr [rsi + 0x94], 1048576
    ja .Lreturn
    cmp eax, [rsi + 0x94]
    jae .Lreturn
    mov rdx, [rsi + 0xA0]
    test rdx, rdx
    jz .Lreturn
    mov ecx, eax
    shl rcx, 4
    mov ecx, [rdx + rcx + 4]
    test ecx, ecx
    jns .Lreturn
    cmp ecx, [rbx + 12]
    jne .Lreturn
    mov r11d, [rsi + 0x28]              // tick
    cmp r11d, 2
    jle .Lreturn
    mov r10, [rsi + 0x368]              // _globals_
    test r10, r10
    jz .Lreturn
    imul edi, edi, 0x198
    lea r10, [r10 + rdi + 0x2B0]        // Input of this player

    // Dodge: pressed exactly on its tick. Direction is held for three ticks
    // in case the game buffers the press.
    mov rax, [rbx + 0x18]               // low: tick, high: MovementInputDirection or 0
    test eax, eax
    jle .Lparry
    mov ecx, r11d
    sub ecx, eax
    cmp ecx, 2
    ja .Lparry
    test ecx, ecx
    jnz .Ldirection
    mov [r10 + 0x50], r11d              // Dodge.down
    lea edx, [r11 - 1]
    mov [r10 + 0x4C], edx               // Dodge.up
    lock inc dword ptr [rbx + 0x34]
.Ldirection:
    shr rax, 32
    test eax, eax
    jz .Lparry
    mov [r10 + 0x15C], eax

.Lparry:
    // Parry: pressed exactly on its tick, like Dodge.
    mov eax, [rbx + 0x10]
    test eax, eax
    jle .Lface
    cmp eax, r11d
    jne .Lface
    mov [r10 + 0x98], r11d              // Parry.down
    lea edx, [r11 - 1]
    mov [r10 + 0x94], edx               // Parry.up
    lock inc dword ptr [rbx + 0x30]

.Lface:
    mov rdi, [rbx + 0x20]               // low: yaw (FP radians), high: last tick
    mov rcx, rdi
    shr rcx, 32
    sub ecx, r11d
    cmp ecx, 60                         // expired, or left over from another session
    ja .Lreturn
    // TransformComponent, same guards as the other updaters.
    mov eax, [rbx + 0x28]
    test eax, eax
    jle .Lreturn
    cmp dword ptr [rsi + 0xD0], 4096
    ja .Lreturn
    cmp eax, [rsi + 0xD0]
    jae .Lreturn
    mov ecx, [rsi + 0xBC]
    cmp ecx, 16
    ja .Lreturn
    mov rdx, [rsi + 0xB0]
    test rdx, rdx
    jz .Lreturn
    mov r8d, 64
    shl r8d, cl
    cmp eax, r8d
    jae .Lreturn
    mov r8d, [rbx + 8]
    shl r8, cl
    lea rdx, [rdx + r8*8]
    bt qword ptr [rdx], rax
    jnc .Lreturn
    mov r9, [rsi + 0xC8]
    test r9, r9
    jz .Lreturn
    imul ecx, eax, 0x60
    add r9, rcx
    cmp [r9], eax
    jne .Lreturn
    test byte ptr [r9 + 8], 1
    jnz .Lreturn
    cmp dword ptr [r9 + 4], 32          // stride: refuse a changed layout
    jne .Lreturn
    movsxd rcx, dword ptr [r9 + 0x0C]
    test ecx, ecx
    jle .Lreturn
    lea rdx, [rcx*8]
    movsxd rax, dword ptr [r9 + 0x14]
    cmp rax, rdx
    jl .Lreturn
    mov rdx, rcx
    shl rdx, 5
    add rdx, rax
    movsxd rax, dword ptr [r9 + 0x10]
    cmp rax, rdx
    jl .Lreturn
    mov rdx, [r9 + 0x18]
    test rdx, rdx
    jz .Lreturn
    mov eax, [rbx + 8]
    movzx eax, word ptr [rdx + rax*2]
    cmp eax, 0xFFFF
    je .Lreturn
    cmp eax, [r9 + 0x50]
    jge .Lreturn
    xor edx, edx
    div ecx                             // eax = block, edx = slot
    cmp eax, [r9 + 0x40]
    jge .Lreturn
    mov rcx, [r9 + 0x38]
    test rcx, rcx
    jz .Lreturn
    mov rcx, [rcx + rax*8]
    test rcx, rcx
    jz .Lreturn
    mov r8, [rbx + 8]
    cmp [rcx + rdx*8], r8
    jne .Lreturn
    shl edx, 5
    add edx, [r9 + 0x14]
    add rcx, rdx
    test byte ptr [rcx + 0x1C], 1       // full quaternion: +0x14 is not a yaw
    jnz .Lreturn
    cmp [rcx + 0x14], edi
    je .Lreturn
    mov [rcx + 0x14], edi
    cmp byte ptr [r9 + 0x5D], 0
    je .Lreturn
    mov rcx, [r9 + 0x48]
    test rcx, rcx
    jz .Lreturn
    lock bts qword ptr [rcx], rax
.Lreturn:
    pop rdi
    pop rsi
    pop rbx
    ret
NrfwCombatUpdateEnd:
