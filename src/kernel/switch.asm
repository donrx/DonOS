bits 32

global task_switch

; void task_switch(uint32_t* old_esp, uint32_t new_esp)

task_switch:
    ; save registers (all other is caller saved)
    push ebp;
    push edi;
    push esi;
    push ebx;

    ; [esp + 20] is the first agrument (old_esp pointer).
    ; write our esp into our current stack so it can be resume later
    mov eax, [esp + 20]
    mov [eax], esp
   
    ; [esp+24] is the second agrument (new_esp value).
    ; switch to the next task's stack
    mov esp, [esp + 24]

    ; restore the new task's callee-saved registers
    ; for a brand new task these are all zero
    ; for a previously run task these are whatever it had when it switched out
    pop ebx
    pop esi 
    pop edi 
    pop ebp

    ; for a new task, it pop entry() then jump into it
    ; for an existing task this returns back into schedule
    ret
