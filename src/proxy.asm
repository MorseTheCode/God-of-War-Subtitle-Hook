.DATA
extern CheckCustomSpeaker: proc
extern TrampolineReturnNormal: qword
extern TrampolineReturnCustom: qword
extern TrampolineReturnJZ: qword

.CODE

AsmTrampoline PROC
    ; Save volatile GPRs
    push rcx
    push rdx
    push r8
    push r9
    push r10
    push r11
    push rax

    ; Align stack and allocate space for XMM0-XMM5 (6 * 16 = 96 bytes) + 32 bytes shadow space = 128 bytes
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 128

    ; Save volatile XMM registers (XMM0-XMM5)
    movaps [rsp + 32], xmm0
    movaps [rsp + 48], xmm1
    movaps [rsp + 64], xmm2
    movaps [rsp + 80], xmm3
    movaps [rsp + 96], xmm4
    movaps [rsp + 112], xmm5

    ; The string we want to check is at [RBP - 0x19] in the game's stack frame!
    ; Game's RBP is stored in [rbp] because we just did push rbp.
    mov rax, [rbp]
    lea rcx, [rax - 19h]

    ; Call the C++ checker
    call CheckCustomSpeaker

    ; Result is in AL. Save it to a safe register or stack.
    ; Saved RAX is at [rbp + 8]
    mov [rbp + 8], al

    ; Restore XMM registers
    movaps xmm0, [rsp + 32]
    movaps xmm1, [rsp + 48]
    movaps xmm2, [rsp + 64]
    movaps xmm3, [rsp + 80]
    movaps xmm4, [rsp + 96]
    movaps xmm5, [rsp + 112]

    ; Restore stack alignment
    mov rsp, rbp
    pop rbp

    ; Restore volatile GPRs, EXCEPT RAX (we want to keep AL)
    pop rax
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdx
    pop rcx

    ; Check if it was a custom speaker
    test al, al
    jnz is_custom_speaker

not_custom_speaker:
    ; Execute original instructions we overwrote (15 bytes)
    ; TEST RDX, RDX
    test rdx, rdx
    
    ; JZ 140843cf1
    jz jump_jz

    ; MOV R8D, 0x40
    mov r8d, 40h

    ; Jump back to the game (to 140843ecf)
    jmp qword ptr [TrampolineReturnNormal]

is_custom_speaker:
    ; It IS a custom speaker! Skip the overwrite entirely!
    ; Jump to 140843cf5
    jmp qword ptr [TrampolineReturnCustom]

jump_jz:
    ; Jump to 140843cf1
    jmp qword ptr [TrampolineReturnJZ]

AsmTrampoline ENDP

END
