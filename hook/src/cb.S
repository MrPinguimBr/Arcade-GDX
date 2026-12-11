    .text
    .globl _call_cb3
# int call_cb3(void *fn, int a, int b, void *c)
# Salva esp em esi para funcionar tanto com callbacks cdecl quanto stdcall.
_call_cb3:
    push %ebp
    mov %esp, %ebp
    push %esi
    mov %esp, %esi
    push 20(%ebp)
    push 16(%ebp)
    push 12(%ebp)
    call *8(%ebp)
    mov %esi, %esp
    pop %esi
    pop %ebp
    ret

    .globl _err_hook
    .globl _err_tramp
# Hook da função de erro do jogo (this em EDI, código na pilha, ret 4).
_err_hook:
    pusha
    mov 36(%esp), %eax
    push %eax
    call _err_filter
    add $4, %esp
    test %eax, %eax
    popa
    jnz 1f
    jmp *_err_tramp
1:
    xor %eax, %eax
    ret $4

    .globl _call_cb4
# int call_cb4(void *fn, int a, int b, void *c, void *d)
_call_cb4:
    push %ebp
    mov %esp, %ebp
    push %esi
    mov %esp, %esi
    push 24(%ebp)
    push 20(%ebp)
    push 16(%ebp)
    push 12(%ebp)
    call *8(%ebp)
    mov %esi, %esp
    pop %esi
    pop %ebp
    ret


    .globl _present_stub
# Substitui 0x841C27..0x841C31 (chamada de IDXGISwapChain::Present). Com g_turbo != 0, SyncInterval = 0
# (sem esperar o vsync), para os quadros do boot passarem mais rapido.
_present_stub:
    incl _g_frames
    cmpl $0, _g_turbo
    je 1f
    xor %eax, %eax
1:
    mov (%ebx), %ecx
    mov 0x20(%ecx), %edx
    push %esi
    push %eax
    push %ebx
    call *%edx
    jmp *_present_ret

    .globl _seq_stub
# Substitui 0x7551F7..0x7551FD (troca de sequencia: le a proxima em [esi+0x40] e chama 0x755C90).
# seq_remap() pode trocar o numero (pular aviso/logos) e desliga o turbo depois do boot.
_seq_stub:
    mov 0x40(%esi), %eax
    push %ecx
    push %edx
    push %eax
    call _seq_remap
    add $4, %esp
    pop %edx
    pop %ecx
    mov %eax, 0x40(%esi)
    push %eax
    mov %esi, %eax
    jmp *_seq_ret
