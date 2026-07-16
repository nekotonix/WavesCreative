/* MSVC-compatible __chkstk (x64): probe stack pages, RAX=size, RSP unchanged. */
    .text
    .globl __chkstk
__chkstk:
    sub    $0x10, %rsp
    mov    %r10, (%rsp)
    mov    %r11, 8(%rsp)
    lea    0x18(%rsp), %r10
    sub    %rax, %r10
    xor    %r11d, %r11d
    cmovb  %r11, %r10
    mov    %gs:0x10, %r11
    cmp    %r11, %r10
    jae    2f
    and    $0xfffffffffffff000, %r10
1:  lea    -0x1000(%r11), %r11
    movb   $0, (%r11)
    cmp    %r11, %r10
    jne    1b
2:  mov    (%rsp), %r10
    mov    8(%rsp), %r11
    add    $0x10, %rsp
    ret
