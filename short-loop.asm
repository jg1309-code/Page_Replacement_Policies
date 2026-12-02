section .data
    msg db 'Hello World!', 10
section .text
    global _start
_start:
    mov ebx, 5
print_loop:
    mov eax, 1
    mov edi, 1
    mov rsi, msg
    mov edx, 13
    syscall
    dec rbx
    jne print_loop
    mov eax, 60
    xor rdi, rdi
    syscall
