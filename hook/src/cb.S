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

    .globl _possess_stub
# Entrada da sequência "Banapass" do jogo (vtable de clSequenceBanapassPossess): avisa e segue.
_possess_stub:
    pushal
    pushfl
    call _possess_notify
    popfl
    popal
    jmp *_possess_orig
