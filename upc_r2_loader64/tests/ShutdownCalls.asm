; Owned x64 machine-profile fixture. Nothing here addresses the game executable.
OPTION CASEMAP:NONE
EXTERN OwnedReleaseBody:PROC
PUBLIC OwnedReleaseTarget, OwnedReleaseTargetEnd, OwnedAllowedCall, OwnedAllowedReturn, OwnedWrongCall
.code
ALIGN 16
OwnedReleaseTarget PROC FRAME
    .endprolog
    ; Exact native-profile first instruction: five bytes, no RSP/nonvolatile change.
    mov qword ptr [rsp+10h],rbx
    jmp OwnedReleaseBody
OwnedReleaseTargetEnd LABEL BYTE
OwnedReleaseTarget ENDP

ALIGN 16
OwnedAllowedCall PROC FRAME
    sub rsp,28h
    .allocstack 28h
    .endprolog
    call OwnedReleaseTarget
OwnedAllowedReturn LABEL BYTE
    add rsp,28h
    ret
OwnedAllowedCall ENDP

ALIGN 16
OwnedWrongCall PROC FRAME
    sub rsp,28h
    .allocstack 28h
    .endprolog
    call OwnedReleaseTarget
    add rsp,28h
    ret
OwnedWrongCall ENDP
END
