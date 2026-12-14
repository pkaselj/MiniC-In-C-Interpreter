# MiniC Interpreter in C

## General
This project implements an interpreter and an experimental Just-In-Time (JIT) compiler for **MiniC** — a lightweight, dynamically typed C-like toy language written entirely in pure C without any third-party dependencies. It features code generation for Windows Intel x86-64 CPUs.

## Frontend (Lexing and Parsing)
It is still WIP and it currently implements the following (lexer and parser) features:
- Arithmetic operations (`+ - * /`) (with proper operator precedence i.e. `2+3*4` parses as `2+(3*4)`)
- Parentheses `3*(2+3)`
- Variables (create on assign)
- Compound assignment (right-associative i.e. `x = y = 1` parses as `x = (y = 1)`)
- Assignment as top-level expression i.e. assignment produces its own value - `x + (y = 4)` parses as `x + 4; y = 4`.
- `;`-delimited statements
- Semantic analysis of left hand side assignability
- Flow control with `if/else`. `else` is associated with the nearest `if`. Condition is `true` if not equal to `0`.
- `while` and `for` loops. Condition is `true` if not equal to `0`.
- `for` loop has optional arguments e.g. valid forms are:
  - `for(x = 1; x < 5; x = x + 1) { x; }` but also,
  - `x = 1; for(; x < 5; x = x + 1) { x; }` and,
  - `x = 1; for(; x < 5; ) { x = x + 1; }`
  - or even an infinite loop: `for(;;){}` so you can shoot yourself in the foot - just like in C *but mini*
- `if/else` and `while` statements are expressions that return value of last interpreted expression i.e. `if(x) { y = 3; z = 4; }` would return `4` assuming `x` was not equal t o `0` 
- Left-associative comparison operators (`== != <= >= < >`) i.e. `x < y < z` is parsed as `((x < y) < z)`
- Unary operators `- + !`, where `!x` is the logical/boolean `not(x)` operator and binary logical operators `&& ||`
- Implemented functions. Functions are defined **only at the beginning of the file (before statements)** as follows: `function fname(arg1, arg2, arg3) { expr1; expr2; }` and are called as follows: `fname(1, 2, 3)`. Return value of the function is its last executed statemened - in this case evaluated value of `expr2`.
- Implemented variables and variable local aliasing - local variables alias global ones. Each function can access its caller's symbols. (for now, maybe remove or keep *closures*).
- Python-style comments `#`

## Backend (JIT Compilation Engine) (x86-64)
The project includes an experimental Just-In-Time (JIT) compilation stage written entirely in pure C without external assemblers or codegen libraries. Instead of relying solely on tree-walk interpretation, the pipeline lowers the Abstract Syntax Tree directly into native x86-64 machine code emitted into executable memory pages.

### Currently Implemented
- **Entry Point & Frame Management:** Full Win x64 calling convention ABI-compliant prologue and epilogue handling (`push rbp`, `mov rbp, rsp`, stack frame teardown, and `ret`).
- **Stack-Machine AST Lowering:** Translates binary expression trees into x86-64 stack-based assembly constructs using `push` and `pop` instructions.
- **Arithmetic Operations:** Native binary encoding for signed integer arithmetic:
  - Addition (`add`)
  - Subtraction (`sub`)
  - Signed Multiplication (`imul`)
- **Local Variables & Stack Preallocation:** Local variable frame layouts with stack space reserved upfront at function entry and accessed via frame pointer relative displacements (`[rbp - offset]`).
- **Function Definitions & Invocation:**
  - JIT compilation of function AST nodes into callable native machine code routines.
  - Windows x64 ABI calling convention support:
    - **32-byte shadow space (home space)** allocation on the stack before calls.
    - **16-byte stack frame alignment** maintenance across call boundaries.
  - Calling external Win32 functions `extern Beep(dwFrequency, dwDurationMs) from "Kernel32.dll"`

### Roadmap & Planned Features
- [x] Signed division (`idiv`) with `cdq` sign extension and remainder handling.
- [x] Comparison operators and flag evaluation (`cmp`, `setcc`).
- [ ] Logical operators
    - [x] `and`
    - [x] `or`
    - [x] `not`
    - [ ] `xor`
- [ ] Flow control and loops (conditional/unconditional relative jumps for `if`, `while`, and `for`).
    - [x] `while` loops
    - [x] `for` loops
    - [x] `if` statement block
- [x] Function calls and ABI stack alignment.
- [x] Local variables and frame pointer relative displacement (`[rbp - offset]`).
- [x] Passing arguments to functions
- [x] Calling external C DLLs
- [x] `return` statements

## Grammar EBNF

Currently implemented grammar EBNF:

```bnf

<S> ::= <extern_fn_def>* *<local_fn_def>* <stmt>*

<arg_list> ::= <expr> ("," <expr>)*
<param_list> ::= <id> ("," <id>)*

<local_fn_def> ::= <func_decl> <block>
<extern_fn_def> ::= "extern" <func_decl> "from" <string>
<func_decl> ::= "function" <id> "(" <param_list>? ")"

<stmt> ::= <expr> ";" | <if_stmt> | <while_stmt> | <for_stmt> | <ret_stmt>
<ret_stmt> ::= "return" <expr>? ";"
<if_stmt> ::= "if" "(" <expr> ")" <block> ( "else" <block> )?
<while_stmt> ::= "while" "(" <expr> ")" <block>
<for_stmt> ::= "for" "(" <expr>? ";" <expr>? ";" <expr>? ")" <block>
<block> ::= "{" <stmt>* "}"

<expr> ::= <assignee> ("=" <expr>)?
<assignee> ::= <logic_or>
<logic_or> ::= <logic_and> ("||" <logic_and>)*
<logic_and> ::= <comparee> ("&&" <comparee>)*
<comparee> ::= <additive> (("==" | "!=" | ">" | "<" | ">=" | "<=") <additive>)*
<additive> ::= <term> (("+" | "-") <term>)*
<term> ::= <unary> (("*" | "/") <unary>)*
<unary> ::= ("!" | "-" | "+") <unary> | <func_call>
<func_call> ::= <primary> ("(" <arg_list>? ")")*
<primary> ::= <number> | <id> | "(" <expr> ")"
```

## Examples

### JIT Compiler Verbose Log Output

```
[INF] :: Program input: 'function fn1(){3+4*4;} function fn2(){10-3*2+4 + fn1();} fn2();'
[Token type=TT_K_FN length=8 data=]
[Token type=TT_ID length=3 data=fn1]
[Token type=TT_O_PAREN length=1 data=]
[Token type=TT_C_PAREN length=1 data=]
[Token type=TT_O_BRACE length=1 data=]
[Token type=TT_NUMBER length=1 data=3.000000]
[Token type=TT_OP_ADD length=1 data=]
[Token type=TT_NUMBER length=1 data=4.000000]
[Token type=TT_OP_MUL length=1 data=]
[Token type=TT_NUMBER length=1 data=4.000000]
[Token type=TT_DELIM length=1 data=]
[Token type=TT_C_BRACE length=1 data=]
[Token type=TT_K_FN length=8 data=]
[Token type=TT_ID length=3 data=fn2]
[Token type=TT_O_PAREN length=1 data=]
[Token type=TT_C_PAREN length=1 data=]
[Token type=TT_O_BRACE length=1 data=]
[Token type=TT_NUMBER length=2 data=10.000000]
[Token type=TT_OP_SUB length=1 data=]
[Token type=TT_NUMBER length=1 data=3.000000]
[Token type=TT_OP_MUL length=1 data=]
[Token type=TT_NUMBER length=1 data=2.000000]
[Token type=TT_OP_ADD length=1 data=]
[Token type=TT_NUMBER length=1 data=4.000000]
[Token type=TT_OP_ADD length=1 data=]
[Token type=TT_ID length=3 data=fn1]
[Token type=TT_O_PAREN length=1 data=]
[Token type=TT_C_PAREN length=1 data=]
[Token type=TT_DELIM length=1 data=]
[Token type=TT_C_BRACE length=1 data=]
[Token type=TT_ID length=3 data=fn2]
[Token type=TT_O_PAREN length=1 data=]
[Token type=TT_C_PAREN length=1 data=]
[Token type=TT_DELIM length=1 data=]
AST_S
 AST_FN_DEF_STMT
.>AST_ID_EXPR
.. fn1
.>AST_BLOCK_STMT
.. AST_BINARY_EXPR
...>AST_NUM_EXPR
.... 3.000000
...>AST_BINARY_EXPR
.... AST_NUM_EXPR
.....>4.000000
.... AST_NUM_EXPR
.....>4.000000
.... TT_OP_MUL
...>TT_OP_ADD
 AST_FN_DEF_STMT
.>AST_ID_EXPR
.. fn2
.>AST_BLOCK_STMT
.. AST_BINARY_EXPR
...>AST_BINARY_EXPR
.... AST_BINARY_EXPR
.....>AST_NUM_EXPR
...... 10.000000
.....>AST_BINARY_EXPR
...... AST_NUM_EXPR
.......>3.000000
...... AST_NUM_EXPR
.......>2.000000
...... TT_OP_MUL
.....>TT_OP_SUB
.... AST_NUM_EXPR
.....>4.000000
.... TT_OP_ADD
...>AST_FN_CALL_EXPR
.... AST_ID_EXPR
.....>fn1
...>TT_OP_ADD
 AST_FN_CALL_EXPR
.>AST_ID_EXPR
.. fn2
====== [SYMBOL TABLE] ======
Symbol [0] - Id: [fn1] - Entry Point: [0x2C0AA730000] / offset [0]
        Local: [] - RBP offset: [-8 / -0x8]
        Local: [] - RBP offset: [-16 / -0x10]
Symbol [1] - Id: [fn2] - Entry Point: [0x2C0AA73004F] / offset [4F]
        Local: [] - RBP offset: [-8 / -0x8]
        Local: [] - RBP offset: [-16 / -0x10]
        Local: [] - RBP offset: [-24 / -0x18]
        Local: [] - RBP offset: [-32 / -0x20]
Symbol [2] - Id: [_entry] - Entry Point: [0x2C0AA7300D1] / offset [D1]
====== [            ] ======
[INF] :: Result from calling the compiled code: [27 / 0x1B]
```

### JIT Exception Handling and Error Output Example

```
=== JIT CRASH DETECTED ===
Exception : 0xC0000005 (ACCESS_VIOLATION)
JIT Base  : 0x0000025A50730000
Crash RIP : 0x0000025A50730058
Offset    : 0x58
Bytes     : 00 48 89 45 E0 48 8B 45 F8 48 8B 4D E0 48 39 C8 [39] 95 C0 0F B6 C0 48 85 C0 0F 85 B7 FF FF FF 48
RAX=0000000000000000 RCX=000000000000000A RDX=0000025A50360000 RBX=0000000000000000
RSP=000000CFB0BAF720 RBP=000000CFB0BAF750 RSI=000000CFB0BAF798 RDI=000000CFB0BAF980
R8 =7FFFFFFFFFFFFFFC R9 =0000000000000000 R10=0000000000000000 R11=0000000000000246
==========================
```

### JIT Compiled Code (w\ Hand-added Annotations)

The generate machine code for the following simple toy example:

```
function fn1()
{
    3+4*4;
}

function fn2()
{
    10 - 3 * 2 + 4 + fn1();
}

fn2();
```
can be seen below:

```
0:  55                      push   rbp                          ; Start of fn1(), function prologue
1:  48 89 e5                mov    rbp,rsp    
4:  48 81 ec 20 00 00 00    sub    rsp,0x20                     ; Reserve space for local variables and align to 16B
b:  48 b8 04 00 00 00 00    movabs rax,0x4                      ; Calculate (3 + 4 * 4) using RAX as accumulator
12: 00 00 00 
15: 48 89 45 f0             mov    QWORD PTR [rbp-0x10],rax
19: 48 b8 04 00 00 00 00    movabs rax,0x4
20: 00 00 00 
23: 48 8b 4d f0             mov    rcx,QWORD PTR [rbp-0x10]
27: 48 0f af c1             imul   rax,rcx
2b: 48 89 45 f8             mov    QWORD PTR [rbp-0x8],rax
2f: 48 b8 03 00 00 00 00    movabs rax,0x3
36: 00 00 00 
39: 48 8b 4d f8             mov    rcx,QWORD PTR [rbp-0x8]
3d: 48 01 c8                add    rax,rcx                      ; Return value stored in RAX
40: 48 89 ec                mov    rsp,rbp                      ; Function epilogue
43: 5d                      pop    rbp                          ; End of fn1(), following visual separator markers
44: c3                      ret
45: cc                      int3
46: cc                      int3
47: cc                      int3
48: cc                      int3
49: cc                      int3
4a: cc                      int3
4b: cc                      int3
4c: cc                      int3
4d: cc                      int3
4e: cc                      int3
4f: 55                      push   rbp                          ; Start of fn2(), function prologue
50: 48 89 e5                mov    rbp,rsp
53: 48 81 ec 30 00 00 00    sub    rsp,0x30                     ; Reserve space for local variables and align to 16B
5a: 48 81 ec 20 00 00 00    sub    rsp,0x20                     ; Reserve 32B of Windows shadow space
61: e8 9a ff ff ff          call   0x0                          ; Call fn1() [relative offset]
66: 48 81 c4 20 00 00 00    add    rsp,0x20                     ; Reclaim shadow space
6d: 48 89 45 f8             mov    QWORD PTR [rbp-0x8],rax      ; Calculate (10-3*2+4 + fn1()) using RAX as accumulatpr
71: 48 b8 04 00 00 00 00    movabs rax,0x4
78: 00 00 00 
7b: 48 89 45 f0             mov    QWORD PTR [rbp-0x10],rax
7f: 48 b8 02 00 00 00 00    movabs rax,0x2
86: 00 00 00 
89: 48 89 45 e0             mov    QWORD PTR [rbp-0x20],rax
8d: 48 b8 03 00 00 00 00    movabs rax,0x3
94: 00 00 00 
97: 48 8b 4d e0             mov    rcx,QWORD PTR [rbp-0x20]
9b: 48 0f af c1             imul   rax,rcx
9f: 48 89 45 e8             mov    QWORD PTR [rbp-0x18],rax
a3: 48 b8 0a 00 00 00 00    movabs rax,0xa
aa: 00 00 00 
ad: 48 8b 4d e8             mov    rcx,QWORD PTR [rbp-0x18]
b1: 48 29 c8                sub    rax,rcx
b4: 48 8b 4d f0             mov    rcx,QWORD PTR [rbp-0x10]
b8: 48 01 c8                add    rax,rcx
bb: 48 8b 4d f8             mov    rcx,QWORD PTR [rbp-0x8]
bf: 48 01 c8                add    rax,rcx                      ; Return value stored in RAX
c2: 48 89 ec                mov    rsp,rbp                      ; Function epilogue
c5: 5d                      pop    rbp                          ; End of fn2()
c6: c3                      ret
c7: cc                      int3
c8: cc                      int3
c9: cc                      int3
ca: cc                      int3
cb: cc                      int3
cc: cc                      int3
cd: cc                      int3
ce: cc                      int3
cf: cc                      int3
d0: cc                      int3
d1: 55                      push   rbp                          ; Start of _entry(), entry point of compiled code
d2: 48 89 e5                mov    rbp,rsp                      
d5: 48 81 ec 10 00 00 00    sub    rsp,0x10
dc: 48 81 ec 20 00 00 00    sub    rsp,0x20
e3: e8 67 ff ff ff          call   0x4f                         ; Call fn2()
e8: 48 81 c4 20 00 00 00    add    rsp,0x20
ef: 48 89 ec                mov    rsp,rbp
f2: 5d                      pop    rbp                          ; End of _entry()
f3: c3                      ret
f4: cc                      int3
f5: cc                      int3
f6: cc                      int3
f7: cc                      int3
f8: cc                      int3
f9: cc                      int3
fa: cc                      int3
fb: cc                      int3
fc: cc                      int3
fd: cc                      int3
```
- * Disassembly was obtained using the [defuse.ca Disassembler](https://defuse.ca/online-x86-assembler.htm)

### CLI Usage Examples

#### Compiling an Expression

Command:

```
PS S:\TEMP\MiniC-Interpreter-C\x64\Debug> .\MiniC-Interpreter-C.exe --eval "j = 0; for (i = 0; i < 3; i = i + 1) { j = j + 3 * i; } j;"
```

Result:

```
[INF] :: ======= START OF PROGRAM
[INF] :: j = 0; for (i = 0; i < 3; i = i + 1) { j = j + 3 * i; } j;
[INF] :: ======= END OF PROGRAM
[Token type=TT_ID length=1 data=j]
[Token type=TT_ASSIGN length=1 data=]
[Token type=TT_NUMBER length=1 data=0.000000]
[Token type=TT_DELIM length=1 data=]
[Token type=TT_K_FOR length=3 data=]
[Token type=TT_O_PAREN length=1 data=]
[Token type=TT_ID length=1 data=i]
[Token type=TT_ASSIGN length=1 data=]
[Token type=TT_NUMBER length=1 data=0.000000]
[Token type=TT_DELIM length=1 data=]
[Token type=TT_ID length=1 data=i]
[Token type=TT_OP_LT length=1 data=]
[Token type=TT_NUMBER length=1 data=3.000000]
[Token type=TT_DELIM length=1 data=]
[Token type=TT_ID length=1 data=i]
[Token type=TT_ASSIGN length=1 data=]
[Token type=TT_ID length=1 data=i]
[Token type=TT_OP_ADD length=1 data=]
[Token type=TT_NUMBER length=1 data=1.000000]
[Token type=TT_C_PAREN length=1 data=]
[Token type=TT_O_BRACE length=1 data=]
[Token type=TT_ID length=1 data=j]
[Token type=TT_ASSIGN length=1 data=]
[Token type=TT_ID length=1 data=j]
[Token type=TT_OP_ADD length=1 data=]
[Token type=TT_NUMBER length=1 data=3.000000]
[Token type=TT_OP_MUL length=1 data=]
[Token type=TT_ID length=1 data=i]
[Token type=TT_DELIM length=1 data=]
[Token type=TT_C_BRACE length=1 data=]
[Token type=TT_ID length=1 data=j]
[Token type=TT_DELIM length=1 data=]
AST_S
 AST_ASSIGN_EXPR
.>AST_ID_EXPR
.. j
.>AST_NUM_EXPR
.. 0.000000
 AST_FOR_STMT
.>AST_ASSIGN_EXPR
.. AST_ID_EXPR
...>i
.. AST_NUM_EXPR
...>0.000000
.>AST_BINARY_EXPR
.. AST_ID_EXPR
...>i
.. AST_NUM_EXPR
...>3.000000
.. TT_OP_LT
.>AST_ASSIGN_EXPR
.. AST_ID_EXPR
...>i
.. AST_BINARY_EXPR
...>AST_ID_EXPR
.... i
...>AST_NUM_EXPR
.... 1.000000
...>TT_OP_ADD
.>AST_BLOCK_STMT
.. AST_ASSIGN_EXPR
...>AST_ID_EXPR
.... j
...>AST_BINARY_EXPR
.... AST_ID_EXPR
.....>j
.... AST_BINARY_EXPR
.....>AST_NUM_EXPR
...... 3.000000
.....>AST_ID_EXPR
...... i
.....>TT_OP_MUL
.... TT_OP_ADD
 AST_ID_EXPR
.>j
====== [SYMBOL TABLE] ======
Symbol [0] - Id: [_entry] - Entry Point: [0x21CC2540000] / offset [0]
        Local: [j] - RBP offset: [-8 / -0x8]
        Local: [i] - RBP offset: [-16 / -0x10]
        Local: [] - RBP offset: [-24 / -0x18]
        Local: [] - RBP offset: [-32 / -0x20]
        Local: [] - RBP offset: [-40 / -0x28]
        Local: [] - RBP offset: [-48 / -0x30]
====== [            ] ======
[INF] :: Result from calling the compiled code: [9 / 0x9]
```

#### Compiling a File

Command:

```
PS S:\TEMP\MiniC-Interpreter-C\x64\Debug> .\MiniC-Interpreter-C.exe --file "..\..\Examples\Test2.mc"
```

Result:

```
[INF] :: ======= START OF PROGRAM
[INF] :: j = 0; for (i = 0; i < 3; i = i + 1) { j = j + 3 * i; } j;
[INF] :: ======= END OF PROGRAM
[Token type=TT_ID length=1 data=j]
[Token type=TT_ASSIGN length=1 data=]
[Token type=TT_NUMBER length=1 data=0.000000]
[Token type=TT_DELIM length=1 data=]
[Token type=TT_K_FOR length=3 data=]
[Token type=TT_O_PAREN length=1 data=]
[Token type=TT_ID length=1 data=i]
[Token type=TT_ASSIGN length=1 data=]
[Token type=TT_NUMBER length=1 data=0.000000]
[Token type=TT_DELIM length=1 data=]
[Token type=TT_ID length=1 data=i]
[Token type=TT_OP_LT length=1 data=]
[Token type=TT_NUMBER length=1 data=3.000000]
[Token type=TT_DELIM length=1 data=]
[Token type=TT_ID length=1 data=i]
[Token type=TT_ASSIGN length=1 data=]
[Token type=TT_ID length=1 data=i]
[Token type=TT_OP_ADD length=1 data=]
[Token type=TT_NUMBER length=1 data=1.000000]
[Token type=TT_C_PAREN length=1 data=]
[Token type=TT_O_BRACE length=1 data=]
[Token type=TT_ID length=1 data=j]
[Token type=TT_ASSIGN length=1 data=]
[Token type=TT_ID length=1 data=j]
[Token type=TT_OP_ADD length=1 data=]
[Token type=TT_NUMBER length=1 data=3.000000]
[Token type=TT_OP_MUL length=1 data=]
[Token type=TT_ID length=1 data=i]
[Token type=TT_DELIM length=1 data=]
[Token type=TT_C_BRACE length=1 data=]
[Token type=TT_ID length=1 data=j]
[Token type=TT_DELIM length=1 data=]
AST_S
 AST_ASSIGN_EXPR
.>AST_ID_EXPR
.. j
.>AST_NUM_EXPR
.. 0.000000
 AST_FOR_STMT
.>AST_ASSIGN_EXPR
.. AST_ID_EXPR
...>i
.. AST_NUM_EXPR
...>0.000000
.>AST_BINARY_EXPR
.. AST_ID_EXPR
...>i
.. AST_NUM_EXPR
...>3.000000
.. TT_OP_LT
.>AST_ASSIGN_EXPR
.. AST_ID_EXPR
...>i
.. AST_BINARY_EXPR
...>AST_ID_EXPR
.... i
...>AST_NUM_EXPR
.... 1.000000
...>TT_OP_ADD
.>AST_BLOCK_STMT
.. AST_ASSIGN_EXPR
...>AST_ID_EXPR
.... j
...>AST_BINARY_EXPR
.... AST_ID_EXPR
.....>j
.... AST_BINARY_EXPR
.....>AST_NUM_EXPR
...... 3.000000
.....>AST_ID_EXPR
...... i
.....>TT_OP_MUL
.... TT_OP_ADD
 AST_ID_EXPR
.>j
====== [SYMBOL TABLE] ======
Symbol [0] - Id: [_entry] - Entry Point: [0x21CC2540000] / offset [0]
        Local: [j] - RBP offset: [-8 / -0x8]
        Local: [i] - RBP offset: [-16 / -0x10]
        Local: [] - RBP offset: [-24 / -0x18]
        Local: [] - RBP offset: [-32 / -0x20]
        Local: [] - RBP offset: [-40 / -0x28]
        Local: [] - RBP offset: [-48 / -0x30]
====== [            ] ======
[INF] :: Result from calling the compiled code: [9 / 0x9]
```


### Interactive / REPL Example (from Python example)

```
> x;
Error: Symbol [x] not defined!
> x = 3;
3.0
> 2 * x;
6.0
> x;
3.0
> x = 2*x;
6.0
> x;
6.0
> x = y = 5;
5.0
> x; y;
5.0
5.0
> x = 2 * y = 5;
Error: Could not assign to node of type: [<class 'lib.common_defs.BinaryExpressionNode'>]
> x; y = 3 * (2 + x);
5.0
21.0
> if(x) { y  = 4; } else { y = 5; }
4.0
> y;
4.0
> x = 0;
0.0
> if(x) { y  = 4; } else { y = 5; }
5.0
> y;
5.0
> x = 3; y = 20;
3.0
20.0
> while(x) { x = x - 1; y = y + 1; }
23.0
> y;
23.0
> x;
0.0
> for(x = 1; x < 5; x = x + 1){ x; }
4.0
> x = 1; y = 0;
1.0
0.0
> x && y || x && y;
0.0
> function a(b, c, d){ b + c * d; }
> a(2, 3, 4); 
14.0
> function a(arg1) { arg1 + arg2; }
> function b(arg2) { a(arg2); }
> b(1);
2.0
```

### Valgrind Results

```
valgrind --leak-check=full --show-leak-kinds=all \
                --track-origins=yes --verbose ./program
==890== Memcheck, a memory error detector
==890== Copyright (C) 2002-2022, and GNU GPL'd, by Julian Seward et al.
==890== Using Valgrind-3.22.0-bd4db67b1d-20231031 and LibVEX; rerun with -h for copyright info
==890== Command: ./program
==890==
--890-- Valgrind options:
--890--    --leak-check=full
--890--    --show-leak-kinds=all
--890--    --track-origins=yes
--890--    --verbose
--890-- Contents of /proc/version:
--890--   Linux version 6.6.87.2-microsoft-standard-WSL2 (root@439a258ad544) (gcc (GCC) 11.2.0, GNU ld (GNU Binutils) 2.37) #1 SMP PREEMPT_DYNAMIC Thu Jun  5 18:30:46 UTC 2025
--890--
--890-- Arch and hwcaps: AMD64, LittleEndian, amd64-cx16-lzcnt-rdtscp-sse3-ssse3-avx-avx2-bmi-f16c-rdrand-rdseed
--890-- Page sizes: currently 4096, max supported 4096
--890-- Valgrind library directory: /usr/libexec/valgrind
--890-- Reading syms from /mnt/s/TEMP/MiniC-Interpreter-C/program
--890-- Reading syms from /usr/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2
--890--   Considering /usr/lib/debug/.build-id/52/0e05878220fb2fc6d28ff46b63b3fd5d48e763.debug ..
--890--   .. build-id is valid
--890-- Reading syms from /usr/libexec/valgrind/memcheck-amd64-linux
--890--    object doesn't have a dynamic symbol table
--890-- Scheduler: using generic scheduler lock implementation.
--890-- Reading suppressions file: /usr/libexec/valgrind/default.supp
==890== embedded gdbserver: reading from /tmp/vgdb-pipe-from-vgdb-to-890-by-kaso-on-???
==890== embedded gdbserver: writing to   /tmp/vgdb-pipe-to-vgdb-from-890-by-kaso-on-???
==890== embedded gdbserver: shared mem   /tmp/vgdb-pipe-shared-mem-vgdb-890-by-kaso-on-???
==890==
==890== TO CONTROL THIS PROCESS USING vgdb (which you probably
==890== don't want to do, unless you know exactly what you're doing,
==890== or are doing some strange experiment):
==890==   /usr/bin/vgdb --pid=890 ...command...
==890==
==890== TO DEBUG THIS PROCESS USING GDB: start GDB like this
==890==   /path/to/gdb ./program
==890== and then give GDB the following command
==890==   target remote | /usr/bin/vgdb --pid=890
==890== --pid is optional if only one valgrind process is running
==890==
--890-- REDIR: 0x4028b00 (ld-linux-x86-64.so.2:strlen) redirected to 0x580c2e1a (???)
--890-- REDIR: 0x40272b0 (ld-linux-x86-64.so.2:index) redirected to 0x580c2e34 (???)
--890-- Reading syms from /usr/libexec/valgrind/vgpreload_core-amd64-linux.so
--890-- Reading syms from /usr/libexec/valgrind/vgpreload_memcheck-amd64-linux.so
==890== WARNING: new redirection conflicts with existing -- ignoring it
--890--     old: 0x04028b00 (strlen              ) R-> (0000.0) 0x580c2e1a ???
--890--     new: 0x04028b00 (strlen              ) R-> (2007.0) 0x0484f340 strlen
--890-- REDIR: 0x40274e0 (ld-linux-x86-64.so.2:strcmp) redirected to 0x4850460 (strcmp)
--890-- REDIR: 0x4026910 (ld-linux-x86-64.so.2:mempcpy) redirected to 0x4853cd0 (mempcpy)
--890-- Reading syms from /usr/lib/x86_64-linux-gnu/libc.so.6
--890--   Considering /usr/lib/debug/.build-id/27/4eec488d230825a136fa9c4d85370fed7a0a5e.debug ..
--890--   .. build-id is valid
--890-- REDIR: 0x4028ca0 (ld-linux-x86-64.so.2:strncmp) redirected to 0x484fc90 (strncmp)
--890-- REDIR: 0x4917050 (libc.so.6:strnlen) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x49170e0 (libc.so.6:strpbrk) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x49151a0 (libc.so.6:strcmp) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x492e3b0 (libc.so.6:wcsnlen) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4914290 (libc.so.6:memset) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x492db20 (libc.so.6:wcslen) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x49993f0 (libc.so.6:__memcpy_chk) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4914200 (libc.so.6:memrchr) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x492e350 (libc.so.6:wcsncpy) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4913720 (libc.so.6:memcpy@@GLIBC_2.14) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x492c8e0 (libc.so.6:wcschr) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4915090 (libc.so.6:index) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4917110 (libc.so.6:rindex) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x492c990 (libc.so.6:wcscmp) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x49144b0 (libc.so.6:stpncpy) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x493aeb0 (libc.so.6:wmemchr) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4916ef0 (libc.so.6:strncmp) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4914510 (libc.so.6:strcasecmp) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4916310 (libc.so.6:strcspn) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x492d8f0 (libc.so.6:wcscpy) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4915020 (libc.so.6:strcat) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4916df0 (libc.so.6:strncasecmp_l) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4915110 (libc.so.6:strchrnul) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4913630 (libc.so.6:bcmp) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x49162a0 (libc.so.6:strcpy) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x49145b0 (libc.so.6:strcasecmp_l) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4916cc0 (libc.so.6:strlen) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4916f90 (libc.so.6:strncpy) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x493af30 (libc.so.6:wmemcmp) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4999510 (libc.so.6:__memmove_chk) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
==890== WARNING: new redirection conflicts with existing -- ignoring it
--890--     old: 0x049eaa10 (__memcpy_chk_avx_una) R-> (2030.0) 0x04853dd0 __memcpy_chk
--890--     new: 0x049eaa10 (__memcpy_chk_avx_una) R-> (2024.0) 0x04853740 __memmove_chk
--890-- REDIR: 0x4914440 (libc.so.6:stpcpy) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4913fc0 (libc.so.6:memmove) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
==890== Preferring higher priority redirection:
--890--     old: 0x049eaa40 (__memcpy_avx_unalign) R-> (2018.0) 0x04851580 __memcpy_avx_unaligned_erms
--890--     new: 0x049eaa40 (__memcpy_avx_unalign) R-> (2018.1) 0x04852d60 memmove
--890-- REDIR: 0x49135b0 (libc.so.6:memchr) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x49172e0 (libc.so.6:strspn) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x49140e0 (libc.so.6:mempcpy) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x4916d50 (libc.so.6:strncasecmp) redirected to 0x483d1c0 (_vgnU_ifunc_wrapper)
--890-- REDIR: 0x49ef630 (libc.so.6:__strrchr_avx2) redirected to 0x484ed20 (rindex)
--890-- REDIR: 0x49ed780 (libc.so.6:__strlen_avx2) redirected to 0x484f220 (strlen)
--890-- REDIR: 0x49ecde0 (libc.so.6:__strchrnul_avx2) redirected to 0x48537b0 (strchrnul)
--890-- REDIR: 0x49eaa40 (libc.so.6:__memcpy_avx_unaligned_erms) redirected to 0x4852d60 (memmove)
--890-- REDIR: 0x490f650 (libc.so.6:malloc) redirected to 0x48467b0 (malloc)
Program input: '3*5+15-2;'
--890-- REDIR: 0x49ee860 (libc.so.6:__strncmp_avx2) redirected to 0x484fab0 (strncmp)
--890-- REDIR: 0x49eb440 (libc.so.6:__memset_avx2_unaligned_erms) redirected to 0x4852c50 (memset)
--890-- REDIR: 0x49eaa00 (libc.so.6:__mempcpy_avx_unaligned_erms) redirected to 0x48538d0 (mempcpy)
[Token type=TT_NUMBER length=1 data=3.000000]
[Token type=TT_OP_MUL length=1 data=]
[Token type=TT_NUMBER length=1 data=5.000000]
[Token type=TT_OP_ADD length=1 data=]
[Token type=TT_NUMBER length=2 data=15.000000]
[Token type=TT_OP_SUB length=1 data=]
[Token type=TT_NUMBER length=1 data=2.000000]
[Token type=TT_DELIM length=1 data=]
--890-- REDIR: 0x490fd30 (libc.so.6:free) redirected to 0x4849820 (free)
AST_S
 AST_BINARY_EXPR
.>AST_BINARY_EXPR
.. AST_BINARY_EXPR
...>AST_NUM_EXPR
.... 3.000000
...>AST_NUM_EXPR
.... 5.000000
...>TT_OP_MUL
.. AST_NUM_EXPR
...>15.000000
.. TT_OP_ADD
.>AST_NUM_EXPR
.. 2.000000
.>TT_OP_SUB
[VT_NUMBER]=28.000000
==890==
==890== HEAP SUMMARY:
==890==     in use at exit: 0 bytes in 0 blocks
==890==   total heap usage: 35 allocs, 35 frees, 2,032 bytes allocated
==890==
==890== All heap blocks were freed -- no leaks are possible
==890==
==890== ERROR SUMMARY: 0 errors from 0 contexts (suppressed: 0 from 0)
```

### Code Examples

Code examples can be found in [./examples](./examples).

- [Examples](./Examples/)
  - [Fibonacci Sum](./Examples/Fibonacci.mc) - Counts the sum of first `n` Fibonacci numbers
  - [Factorial](./Examples/Factorial.mc) - Calculates the factorial of a number `n`
  - [Collatz Conjecture](./Examples/Collatz.mc) - Counts the number of steps required for number `n` according to the Collatz Conjecture
  - [Integer Inverse](./Examples/IntInv.mc) - Integer inverses a number e.g. 12345 becomes 54321
  - [Modulo Exponent](./Examples/ModExp.mc) - Efficiently counts the following iterative expression: $b^{n} \mod {m} = ((b \mod {m}) (b^{n-1} \mod {m})) \mod {m}$
  - [Beep](./Examples/Beep.mc) - Calls an external, Win32 function `BOOL Beep(DWORD dwFrequency, DWORD dwDurationMs)` dynamically loaded from `Kernel32.dll`

#### Example: Modulo Exponent

```
# Returns b squared in m-modulo arithmetic
function modsqr(b, m)
{
    return (b * b) % m;
}

# Efficient calculation of b to the power of n in m-modulo arithmetic 
function modexp(b, n, m)
{
    if(n == 1)
    {
        return b;
    }
    else
    {
        return (modsqr(b, m) * modexp(b, n - 1, m)) % m;
    }
}

function main()
{
    return modexp(5, 3, 4);
}

main();
```

#### Example: Beep

```
# Calls Win32 function Beep()

extern function Beep(frequency, duration) from "Kernel32.dll"

function main()
{
    Beep(750, 2000);
}

main();

```

## Using the Interpreter

~To use the interpreter in interactive mode/REPL, run it as `python main.py --interactive` or `python main.py -i`. To interpret code from a file,
run `python main.py --file <file>` or `python main.py -f <file>` where `<file>` is path to a file that contains *Mini-C* code e.g. `python main.py --file .\examples\fibonacci_sum.mc`.~

### Windows

Compile with Visual Studio or MinGW compiler and run.

### Linux

Build with make `MODE=release make` or `MODE=debug make`. Run valgrind checks with `MODE=debug make valgrind`. Clean with `make clean`

## Extending the Language
Implement in future:
- [ ] `NULL` value - remove var from env?
- [x] Flow control and loops - `if else while`
- [x] `for` loop (implemented as `while` internally)
- [ ] Implement `elseif` keyword
- [x] Implement comparison operators (`== > < >= <= !=`)
- [ ] Implement booleans
- [x] Implement logical operators `|| &&`
- [x] Unary `- + !`
- [x] Functions
- [ ] Decide on closures or not
- [ ] Implement function overloading
- [ ] Structures and classes
- [ ] Noop expressions (extra delimiters `;`)
- [ ] `||` and `&&` _shortcircuiting_
- [x] Comments
- [x] File execution
- [ ] Function validation pass - referencing non-existing symbols
- [ ] Scientific notation numbers
- [x] owned String destructor
- [x] More than 8B for addressing local variables, allowing for more than 8 local variables