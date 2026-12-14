#include <JitCompiler.h>

#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#if defined(_WIN32)

#if !defined(_M_AMD64) || !defined(_M_X64)
#error "JIT Compiler for Win32 supoprts only AMD64 processors (Intel x86-64)"
#endif // !defined(_M_AMD64)

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#else

#error "JIT Compiler only supported on the following platforms: Win32x64"

#endif // defined(WIN32)

// --------------------------------------------

// Lower DoubleWord of a QuadWord
#define LODWORD(_Q) (_Q & 0xFFFFFFFF)
// Upper DoubleWord of a QuadWord
#define HIDWORD(_Q) ((_Q >> 32) & 0xFFFFFFFF)

// Calculate offset from BASE to DEST (for jumps or calls)
// butmake sure its encoded in uint32 twos complement 
#define OFFSET_32B(BASE, DEST) (uint32_t)( (int64_t)DEST - (int64_t)BASE )

// Mask and Left-Shift
#define _MLS(_V, _M, _S) (( _V & _M ) << _S)

// Right-Shift and Mask
#define _RSM(_V, _M, _S) (( _V >> _S ) & _M)

// Take i-th least significant byte from multibyte word
#define _BYTE_OF(_V, _B) _RSM(_V, 0xFF, (8 * _B))

// MODRM MOD values
typedef enum _enu_modrm_mod
{
	MOD_RR = 0b11,	/* Register to Register */
	MOD_O0 = 0b00,	/* Addressing mode - immediate */
	MOD_O8 = 0b01,   /* Addressing mode - 8-bit offset */
	MOD_O32 = 0b10,  /* Addressing mode - 32-bit offset */
} enu_modrm_mod;

#define _MODRM(_MOD, _REG, _RM) (_MLS(_MOD, 0x03, 6) | _MLS(_REG, 0x07, 3) | _MLS(_RM, 0x07, 0))
// RM value to signal SIB usage
#define _RM_SIB 4 

#define _SIB(_S, _I, _B) (_MLS(_S, 0x03, 6) | _MLS(_I, 0x07, 3) | _MLS(_B, 0x07, 0))
typedef enum _enu_sib_scale
{
	SIB_S_1 = 0b00,
	SIB_S_2 = 0b01,
	SIB_S_4 = 0b10,
	SIB_S_8 = 0b11
} enu_sib_scale;


#define _REX(_W, _R, _X, _B) (0x40 | (_W << 3) | (_R << 2) | (_X << 1) | (_B << 0))

typedef enum _enu_register
{
	/* Special values */
	REG_SIB_NO_REG = 4, // SIB value for specifying that register is not used

	/* 8-bit GP */
	REG_AL		= 0,
	REG_CL		= 1,
	REG_DL		= 2,
	REG_BL		= 3,
	REG_AH		= 4,	REG_SPL1 = 4,
	REG_CH		= 5,	REG_BPL1 = 5,
	REG_DH		= 6,	REG_SIL1 = 6,
	REG_BH		= 7,	REG_DIL1 = 7,
	REG_R8L		= 8,
	REG_R9L		= 9,
	REG_R10L	= 10,
	REG_R11L	= 11,
	REG_R12L	= 12,
	REG_R13L	= 13,
	REG_R14L	= 14,
	REG_R15L	= 15,

	/* 16-bit GP */
	REG_AX = 0,
	REG_CX = 1,
	REG_DX = 2,
	REG_BX = 3,
	REG_SP = 4,
	REG_BP = 5,
	REG_SI = 6,
	REG_DI = 7,
	REG_R8W = 8,
	REG_R9W = 9,
	REG_R10W = 10,
	REG_R11W = 11,
	REG_R12W = 12,
	REG_R13W = 13,
	REG_R14W = 14,
	REG_R15W = 15,

	/* 32-bit GP */
	REG_EAX = 0,
	REG_ECX = 1,
	REG_EDX = 2,
	REG_EBX = 3,
	REG_ESP = 4,
	REG_EBP = 5,
	REG_ESI = 6,
	REG_EDI = 7,
	REG_R8D = 8,
	REG_R9D = 9,
	REG_R10D = 10,
	REG_R11D = 11,
	REG_R12D = 12,
	REG_R13D = 13,
	REG_R14D = 14,
	REG_R15D = 15,

	/* 64-bit GP */
	REG_RAX = 0,
	REG_RCX = 1,
	REG_RDX = 2,
	REG_RBX = 3,
	REG_RSP = 4,
	REG_RBP = 5,
	REG_RSI = 6,
	REG_RDI = 7,
	REG_R8 = 8,
	REG_R9 = 9,
	REG_R10 = 10,
	REG_R11 = 11,
	REG_R12 = 12,
	REG_R13 = 13,
	REG_R14 = 14,
	REG_R15 = 15,

	/* 80-bit x87 */
	REG_ST0 = 0,
	REG_ST1 = 1,
	REG_ST2 = 2,
	REG_ST3 = 3,
	REG_ST4 = 4,
	REG_ST5 = 5,
	REG_ST6 = 6,
	REG_ST7 = 7,

	/* 64-bit MMX */
	REG_MMX0 = 0,
	REG_MMX1 = 1,
	REG_MMX2 = 2,
	REG_MMX3 = 3,
	REG_MMX4 = 4,
	REG_MMX5 = 5,
	REG_MMX6 = 6,
	REG_MMX7 = 7,

	// Alterinative numerations
	REG_MMX0_ALT = 8,
	REG_MMX1_ALT = 9,
	REG_MMX2_ALT = 10,
	REG_MMX3_ALT = 11,
	REG_MMX4_ALT = 12,
	REG_MMX5_ALT = 13,
	REG_MMX6_ALT = 14,
	REG_MMX7_ALT = 15,

	/* 128-bit XMM */
	REG_XMM0 = 0,
	REG_XMM1 = 1,
	REG_XMM2 = 2,
	REG_XMM3 = 3,
	REG_XMM4 = 4,
	REG_XMM5 = 5,
	REG_XMM6 = 6,
	REG_XMM7 = 7,
	REG_XMM8 = 8,
	REG_XMM9 = 9,
	REG_XMM10 = 10,
	REG_XMM11 = 11,
	REG_XMM12 = 12,
	REG_XMM13 = 13,
	REG_XMM14 = 14,
	REG_XMM15 = 15,

	/* 256-bit YMM */
	REG_YMM0 = 0,
	REG_YMM1 = 1,
	REG_YMM2 = 2,
	REG_YMM3 = 3,
	REG_YMM4 = 4,
	REG_YMM5 = 5,
	REG_YMM6 = 6,
	REG_YMM7 = 7,
	REG_YMM8 = 8,
	REG_YMM9 = 9,
	REG_YMM10 = 10,
	REG_YMM11 = 11,
	REG_YMM12 = 12,
	REG_YMM13 = 13,
	REG_YMM14 = 14,
	REG_YMM15 = 15,

	/* 16-bit segment */
	REG_ES = 0,
	REG_CS = 1,
	REG_SS = 2,
	REG_DS = 3,
	REG_FS = 4,
	REG_GS = 5,

	// Alternative numerations
	REG_ES_ALT = 8,
	REG_CS_ALT = 9,
	REG_SS_ALT = 10,
	REG_DS_ALT = 11,
	REG_FS_ALT = 12,
	REG_GS_ALT = 13,

	/* 32-bit control */
	REG_CR0 = 0,
	REG_CR1 = 1,
	REG_CR2 = 2,
	REG_CR3 = 3,
	REG_CR4 = 4,
	REG_CR5 = 5,
	REG_CR6 = 6,
	REG_CR7 = 7,
	REG_CR8 = 8,
	REG_CR9 = 9,
	REG_CR10 = 10,
	REG_CR11 = 11,
	REG_CR12 = 12,
	REG_CR13 = 13,
	REG_CR14 = 14,
	REG_CR15 = 15,

	/* 32-bit debug */
	REG_DR0 = 0,
	REG_DR1 = 1,
	REG_DR2 = 2,
	REG_DR3 = 3,
	REG_DR4 = 4,
	REG_DR5 = 5,
	REG_DR6 = 6,
	REG_DR7 = 7,
	REG_DR8 = 8,
	REG_DR9 = 9,
	REG_DR10 = 10,
	REG_DR11 = 11,
	REG_DR12 = 12,
	REG_DR13 = 13,
	REG_DR14 = 14,
	REG_DR15 = 15

} enu_register;


// --------------------------------------------

// Structure that describes local (named and unnamed) variables.
typedef struct _local
{
	String loc_id;
	size_t rbp_offset; // Absolute value, offset from rbp is always negative
} local;

// Currently, `return` statements are implemented by issuing
// a relative jump to function epilogue. At the time of definition we don't
// know the relative offset to the destination so we record the location
// where return jump was issues so we can populate it later
typedef struct _retjmp
{
	uint32_t* rip_base;			// Pointer to the base address of relative jump
								// (intruction after issuing JMP)
	uint32_t* jmp_placeholder;	// Pointer to the placeholder of jump instruction
								// Populated @ the end of the fn. when we know
								// where the epilogue is located so we can
								// *jmp_placeholder = (epilogue_addr - rip_base);
} retjmp;

typedef struct _symbol
{
	String sym_id;
	const char* sym_entry_point;
	BOOL bLocal;
	union
	{
		struct
		{
			List* locals; // List<local*>, list of local variables
			List* retjmps; // List<retjmp*> list of addresses that jump to fn epilogue
		} local;

		struct 
		{
			HMODULE hModule;
		} external;
	} u;

} symbol;

typedef struct _executable
{
	unsigned char* page_base;
	unsigned char* entry_point;
	unsigned char* current_pos;
	size_t max_size;
	size_t current_size;
	List* symbol_table; // List<symbol>
	NONOWNING symbol* current_symbol;
} executable;

NONOWNING local* _jit_exe_allocate_local_variable(executable* exe, StringView id);

// -----

executable* _jit_exe_initialize()
{
	executable* exe = (executable*)malloc(sizeof(executable));
	assert(exe);

	exe->max_size = 40960; // 10 pages
	exe->page_base = VirtualAlloc(NULL, exe->max_size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
	exe->current_pos = exe->page_base;
	exe->entry_point = NULL;
	exe->current_size = 0;
	exe->symbol_table = list_create();
	exe->current_symbol = NULL;

	return exe;
}

void _jit_exe_free(executable* exe)
{
	if (exe)
	{
		list_free(exe->symbol_table);
		memset(exe, 0, sizeof(executable));
		free(exe);
	}
}

void __jit_symbol_dtor(void* sym)
{
	if (!sym)
		return;

	symbol* sym2 = (symbol*)sym;
	sv_free(sym2->sym_id);
	sym2->sym_entry_point = NULL;

	if (sym2->bLocal)
	{
		if (sym2->u.local.locals)
			list_free(sym2->u.local.locals);

		if (sym2->u.local.retjmps)
			list_free(sym2->u.local.retjmps);
	}
	else
	{
		if(sym2->u.external.hModule)
			FreeLibrary(sym2->u.external.hModule);
	}

	free(sym2);
}


NONOWNING symbol* _jit_exe_register_symbol(executable* exe, const StringView sym_id)
{
	assert(exe);
	assert(exe->symbol_table);

	symbol* sym = (symbol*)malloc(sizeof(symbol));
	assert(sym);
	sym->sym_entry_point = exe->current_pos;
	sym->sym_id = sv_create_copy(sym_id);
	sym->bLocal = TRUE;
	sym->u.local.locals = list_create();
	sym->u.local.retjmps = list_create();

	ListNode* n = list_create_node(sym, __jit_symbol_dtor);
	list_push(exe->symbol_table, n);

	return sym; // NONOWNING ref
}

NONOWNING symbol* _jit_exe_register_extern_symbol(executable* exe, const StringView sym_id, const StringView lib_id)
{
	assert(exe);
	assert(exe->symbol_table);

	symbol* sym = (symbol*)malloc(sizeof(symbol));
	assert(sym);

	//sym->sym_entry_point = exe->current_pos;
	sym->sym_id = sv_create_copy(sym_id);
	sym->bLocal = FALSE;

	// BEGIN Load external symbol
	sym->u.external.hModule = LoadLibrary(lib_id.data);
	if (sym->u.external.hModule == NULL)
	{
		DWORD dwError = GetLastError();
		LogError("_jit_exe_register_extern_symbol() - Could not load module: [%.*s] - Win32 Error [%lu]\n", lib_id.size, lib_id.data, dwError);
		return NULL; // Exit() ? TODO
	}

	sym->sym_entry_point = (const char*)GetProcAddress(sym->u.external.hModule, sym_id.data);
	if (sym->sym_entry_point == NULL)
	{
		DWORD dwError = GetLastError();
		LogError("_jit_exe_register_extern_symbol() - Could not load symbol: [%.*s] from module: [%.*s] - Win32 Error [%lu]\n",
			sym_id.size, sym_id.data,
			lib_id.size, lib_id.data,
			dwError);
		return NULL; // Exit() ? TODO
	}

	// END Load extenal symbol


	ListNode* n = list_create_node(sym, __jit_symbol_dtor);
	list_push(exe->symbol_table, n);

	return sym; // NONOWNING ref
}

void __jit_local_dtor(void* loc)
{
	if (!loc)
		return;

	local* loc2 = (local*)loc;

	sv_free(loc2->loc_id);
	loc2->rbp_offset = 0;

	free(loc);
}

NONOWNING local* _jit_exe_allocate_local_temporary_variable(executable* exe)
{
	StringView id = sv_create_empty();
	local* var = _jit_exe_allocate_local_variable(exe, id);
	sv_free(id);
	return var;
}

void __jit_retjmp_dtor(void* jmp)
{
	if (!jmp)
		return;

	retjmp* jmp2 = (retjmp*)jmp;

	ZeroMemory(jmp2, sizeof(*jmp2));

	free(jmp);
}

NONOWNING retjmp* _jit_exe_register_return_point(executable* exe, uint32_t* rip_base, uint32_t* jmp_placeholder)
{
	assert(exe);
	assert(exe->current_symbol);
	assert(exe->current_symbol->u.local.retjmps);

	assert(rip_base);
	assert(jmp_placeholder);

	retjmp* jmp = (retjmp*)malloc(sizeof(retjmp));
	assert(jmp);

	jmp->rip_base = rip_base;
	jmp->jmp_placeholder = jmp_placeholder;

	ListNode* n = list_create_node(jmp, __jit_retjmp_dtor);
	list_push(exe->current_symbol->u.local.retjmps, n);

	return jmp; // NONWONING ref
}

void _jit_exe_recalculate_return_jumps(executable* exe, uint32_t* fn_epilogue_addr)
{
	assert(exe);
	assert(exe->current_symbol);
	assert(exe->current_symbol->u.local.retjmps);
	assert(fn_epilogue_addr);

	retjmp* var = NULL;
	ListConstIterator* it = list_create_iterator(exe->current_symbol->u.local.retjmps);
	for (; list_iterator_valid(it); list_iterator_advance(it))
	{
		var = list_iterator_get(it);

		assert(var->jmp_placeholder);
		assert(var->rip_base);

		*(var->jmp_placeholder) = OFFSET_32B(var->rip_base, fn_epilogue_addr);
	}
	list_free_iterator(it);
}

NONOWNING local* _jit_exe_allocate_local_variable(executable* exe, StringView id)
{
	assert(exe);
	assert(exe->current_symbol);
	assert(exe->current_symbol->u.local.locals);

	// TODO: Check if it exists first

	local* loc = (local*)malloc(sizeof(local));
	assert(loc);

	if (!sv_is_empty(id))
	{
		loc->loc_id = sv_create_copy(id);
	}
	else
	{
		loc->loc_id = sv_create_empty();
	}

	size_t var_count = list_size(exe->current_symbol->u.local.locals);
	loc->rbp_offset = (var_count + 1) * 8; // Starts on 8 (first var is [rbp - 8], assumes all vars are 64-bit

	ListNode* n = list_create_node(loc, __jit_local_dtor);
	list_push(exe->current_symbol->u.local.locals, n);

	return loc; // NONWONING ref
}

// Returns NULL if doesn't exist
NONOWNING local* _jit_exe_get_local_variable(executable* exe, StringView id)
{
	assert(exe);
	assert(exe->current_symbol);
	assert(exe->current_symbol->u.local.locals);

	if (sv_is_empty(id))
	{
		return NULL;
	}

	local* var = NULL;
	ListConstIterator* it = list_create_iterator(exe->current_symbol->u.local.locals);
	for (; list_iterator_valid(it); list_iterator_advance(it))
	{
		var = list_iterator_get(it);
		assert(var);
		if (sv_equal(var->loc_id, id))
		{
			break;
		}
		var = NULL;
	}
	list_free_iterator(it);

	return var;
}

const char* _jit_exe_get_function_entry_point(executable* exe, const StringView sym_id)
{
	assert(exe);
	assert(!sv_is_empty(sym_id));

	const char* sym_entry = NULL;

	ListConstIterator* it = list_create_iterator(exe->symbol_table);
	for (; list_iterator_valid(it); list_iterator_advance(it))
	{
		symbol* sym = (symbol*)list_iterator_get(it);
		if (sv_equal(sym_id, sym->sym_id))
		{
			sym_entry = sym->sym_entry_point;
			break;
		}
	}
	list_free_iterator(it);

	return sym_entry;
}

NONOWNING symbol* _jit_exe_get_function_info(executable* exe, const StringView sym_id)
{
	assert(exe);
	assert(!sv_is_empty(sym_id));

	symbol* sym_return = NULL;

	ListConstIterator* it = list_create_iterator(exe->symbol_table);
	for (; list_iterator_valid(it); list_iterator_advance(it))
	{
		symbol* sym = (symbol*)list_iterator_get(it);
		if (sv_equal(sym_id, sym->sym_id))
		{
			sym_return = sym;
			break;
		}
	}
	list_free_iterator(it);

	return sym_return;
}

size_t _jit_exe_get_size_of_local_variables(executable* exe)
{
	assert(exe);
	assert(exe->current_symbol);
	assert(exe->current_symbol->u.local.locals);

	// Return 8 Bytes for each local variable
	return 8 * list_size(exe->current_symbol->u.local.locals);
}

void _jit_exe_dump_symbol_table(executable* exe)
{
	assert(exe);
	assert(exe->symbol_table);

	printf("====== [SYMBOL TABLE] ======\n");
	ListConstIterator* it = list_create_iterator(exe->symbol_table);
	for (int i = 0; list_iterator_valid(it); list_iterator_advance(it), i++)
	{
		symbol* sym = (symbol*)list_iterator_get(it);
		printf("Symbol [%d] - Id: [%.*s] - Entry Point: [0x%llX] / offset [%llX]\n",
			i,
			(int)sym->sym_id.size,
			sym->sym_id.data,
			sym->sym_entry_point,
			(sym->sym_entry_point - exe->page_base));
		
		if (sym->bLocal)
		{
			ListConstIterator* it_loc = list_create_iterator(sym->u.local.locals);
			for (size_t j = 0; list_iterator_valid(it_loc); list_iterator_advance(it_loc), j++)
			{
				local* loc = (local*)list_iterator_get(it_loc);
				printf("\tLocal: [%.*s] - RBP offset: [-%u / -0x%X]\n", (int)loc->loc_id.size, loc->loc_id.data, loc->rbp_offset, loc->rbp_offset);
			}
			list_free_iterator(it_loc);
		}
	}
	list_free_iterator(it);
	printf("====== [            ] ======\n");

}

void _jit_exe_flush_instruction_cache(executable* exe)
{
	assert(exe);
	assert(exe->page_base);

	BOOL bSuccess = FlushInstructionCache(GetCurrentProcess(), exe->page_base, exe->current_size);
	assert(bSuccess);
}

NONOWNING symbol* _jit_exe_register_entry_point(executable* exe)
{
	assert(exe);
	assert(exe->page_base);
	assert(exe->current_pos);

	StringView id = sv_create("_entry");
	symbol* sym = _jit_exe_register_symbol(exe, id);

	exe->entry_point = exe->current_pos;

	return sym; // NONOWNING ref
}

void _jit_exe_w8(executable* exe, uint8_t byte)
{
	assert(exe);
	assert(exe->current_size + 1 <= exe->max_size);

	*(exe->current_pos++) = byte;
	exe->current_size++;
}


void _jit_exe_w32(executable* exe, uint32_t value)
{
	_jit_exe_w8(exe, _BYTE_OF(value, 0));
	_jit_exe_w8(exe, _BYTE_OF(value, 1));
	_jit_exe_w8(exe, _BYTE_OF(value, 2));
	_jit_exe_w8(exe, _BYTE_OF(value, 3));
}

void _jit_exe_w64(executable* exe, uint64_t value)
{
	_jit_exe_w8(exe, _BYTE_OF(value, 0));
	_jit_exe_w8(exe, _BYTE_OF(value, 1));
	_jit_exe_w8(exe, _BYTE_OF(value, 2));
	_jit_exe_w8(exe, _BYTE_OF(value, 3));
	_jit_exe_w8(exe, _BYTE_OF(value, 4));
	_jit_exe_w8(exe, _BYTE_OF(value, 5));
	_jit_exe_w8(exe, _BYTE_OF(value, 6));
	_jit_exe_w8(exe, _BYTE_OF(value, 7));
}

void _jit_exe_dump_file(executable* exe, const char* output_path)
{
	assert(exe);
	assert(output_path);

	FILE* fp = NULL;
	if (!(fp = fopen(output_path, "wb")))
	{
		return;
	}

	fwrite(exe->page_base, 1, exe->current_size, fp);

	fclose(fp);
}

// --------------------------------------------

void _amd64_emit_mov_r64_imm64(executable* exe, enu_register r64_0, uint64_t imm64_1);
void _amd64_emit_mov_m32_imm32_disp8(executable* exe, uint32_t imm32_0, enu_register rbase, enu_sib_scale scale, uint8_t index, uint8_t disp8);

// ------

// Note: x86-64 Sign extends imm32_0 to 64 bits on stack
void _amd64_emit_push_imm32(executable* exe, uint32_t imm32_0)
{
	_jit_exe_w8(exe, 0x68);
	_jit_exe_w32(exe, imm32_0);
}

void _amd64_emit_push_r64(executable* exe, enu_register r64_0)
{
	_jit_exe_w8(exe, 0x50 + r64_0);
}

void _amd64_emit_push_imm64(executable* exe, uint64_t imm64_0)
{
	_amd64_emit_push_imm32(exe, LODWORD(imm64_0));
	_amd64_emit_mov_m32_imm32_disp8(exe, HIDWORD(imm64_0), REG_RSP, SIB_S_1, REG_SIB_NO_REG, 4); // [RSP + 4] <- HIWORD(imm64)
}

void _amd64_emit_mov_m32_imm32_disp8(executable* exe, uint32_t imm32_0, enu_register rbase, enu_sib_scale scale, uint8_t rindex, uint8_t disp8)
{
	_jit_exe_w8(exe, 0xC7);
	_jit_exe_w8(exe, _MODRM(MOD_O8, 0, _RM_SIB)); // Use SIB with 8b offset
	_jit_exe_w8(exe, _SIB(scale, rindex, rbase)); // [R(rbase) + scale * R(rindex) + ... disp8 (below)]
	_jit_exe_w8(exe, disp8); 
	_jit_exe_w32(exe, imm32_0);
}

// r64_0 <- r64_1
void _amd64_emit_mov_r64_r64(executable* exe, enu_register r64_0, enu_register r64_1)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0)); // REX.W
	_jit_exe_w8(exe, 0x89);
	_jit_exe_w8(exe, _MODRM(MOD_RR, r64_1 /*op2*/, r64_0/*op1*/));
}

//// [R(rbase) + scale * R(rindex)] <- r64_1
//void _amd64_emit_mov_m64_r64_disp8(executable* exe, enu_register r64_1, enu_register rbase, enu_sib_scale scale, enu_register rindex, uint8_t disp8)
//{
//	_jit_exe_w8(exe, _REX(1, 0, 0, 0)); // REX.W
//	_jit_exe_w8(exe, 0x89);
//	_jit_exe_w8(exe, _MODRM(MOD_O8, r64_1 /*op2*/, rbase));
//	_jit_exe_w8(exe, disp8);
//}

// [R(rbase) + scale * R(rindex)] <- r64_1
void _amd64_emit_mov_m64_r64_disp32(executable* exe, enu_register r64_1, enu_register rbase, enu_sib_scale scale, enu_register rindex, uint32_t disp32)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0)); // REX.W
	_jit_exe_w8(exe, 0x89);
	_jit_exe_w8(exe, _MODRM(MOD_O32, r64_1 /*op2*/, rbase));
	_jit_exe_w32(exe, disp32);
}

void _amd64_util_emit_store_local_rsp(executable* exe, enu_register src, uint32_t local_offset)
{
	//uint32_t offset = _BYTE_OF(local_offset, 0);

	//_amd64_emit_mov_m64_r64_disp8(exe, src, REG_RSP, SIB_S_1, REG_SIB_NO_REG, offset);
	_amd64_emit_mov_m64_r64_disp32(exe, src, REG_RSP, SIB_S_1, REG_SIB_NO_REG, local_offset);
}

void _amd64_util_emit_store_local(executable* exe, enu_register src, uint32_t local_offset)
{
	//uint32_t offset = _BYTE_OF(local_offset, 0);
	uint32_t offset = local_offset;
	offset = (uint32_t)(-((int32_t)offset)); // Two's complement

	//_amd64_emit_mov_m64_r64_disp8(exe, src, REG_RBP, SIB_S_1, REG_SIB_NO_REG, offset);
	_amd64_emit_mov_m64_r64_disp32(exe, src, REG_RBP, SIB_S_1, REG_SIB_NO_REG, offset);
}

//// r64_0 <- [R(rbase) + scale * R(rindex) + disp8]
//void _amd64_emit_mov_r64_m64_disp8(executable* exe, enu_register r64_0, enu_register rbase, enu_sib_scale scale, enu_register rindex, uint8_t disp8)
//{
//	_jit_exe_w8(exe, _REX(1, 0, 0, 0)); // REX.W
//	_jit_exe_w8(exe, 0x8B);
//	_jit_exe_w8(exe, _MODRM(MOD_O8, r64_0 /*op2*/, rbase));
//	_jit_exe_w8(exe, disp8);
//}

// r64_0 <- [R(rbase) + scale * R(rindex) + disp8]
void _amd64_emit_mov_r64_m64_disp32(executable* exe, enu_register r64_0, enu_register rbase, enu_sib_scale scale, enu_register rindex, uint32_t disp32)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0)); // REX.W
	_jit_exe_w8(exe, 0x8B);
	_jit_exe_w8(exe, _MODRM(MOD_O32, r64_0 /*op2*/, rbase));
	_jit_exe_w32(exe, disp32);
}

void _amd64_util_emit_load_local_rsp(executable* exe, enu_register dest, uint32_t local_offset)
{
	//uint32_t offset = _BYTE_OF(local_offset, 0);

	//_amd64_emit_mov_r64_m64_disp8(exe, dest, REG_RSP, SIB_S_1, REG_SIB_NO_REG, offset);
	_amd64_emit_mov_r64_m64_disp32(exe, dest, REG_RBP, SIB_S_1, REG_SIB_NO_REG, local_offset);
}

void _amd64_util_emit_load_local(executable* exe, enu_register dest, uint32_t local_offset)
{
	//uint32_t offset = _BYTE_OF(local_offset, 0);
	uint32_t offset = local_offset;

	offset = (uint32_t)(-((int32_t)offset)); // Two's complement

	//_amd64_emit_mov_r64_m64_disp8(exe, dest, REG_RBP, SIB_S_1, REG_SIB_NO_REG, offset);
	_amd64_emit_mov_r64_m64_disp32(exe, dest, REG_RBP, SIB_S_1, REG_SIB_NO_REG, offset);
}

void _amd64_emit_pop_r64(executable* exe, enu_register r64_0)
{
	_jit_exe_w8(exe, 0x58 + r64_0);
}

void _amd64_emit_ret(executable* exe)
{
	_jit_exe_w8(exe, 0xC3); // RET (near)
}

// r64_0 <- imm64_0
void _amd64_emit_mov_r64_imm64(executable* exe, enu_register r64_0, uint64_t imm64_0)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0xB8 + r64_0);
	_jit_exe_w64(exe, imm64_0);
}

// r64_0 <- r64_0 + r64_1
void _amd64_emit_add_r64_r64(executable* exe, enu_register r64_0, enu_register r64_1)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0)); // REX.W
	_jit_exe_w8(exe, 0x01);
	_jit_exe_w8(exe, _MODRM(MOD_RR, r64_1, r64_0));
}

// reg64_0 <- (reg64_0 + imm32_1)
void _amd64_emit_add_r64_imm32(executable* exe, enu_register reg64_0, uint32_t imm32_1)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0x81);
	_jit_exe_w8(exe, _MODRM(MOD_RR, 0, reg64_0));
	_jit_exe_w32(exe, imm32_1);
}

// r64_0 <- r64_0 - r64_1
void _amd64_emit_sub_r64_r64(executable* exe, enu_register r64_0, enu_register r64_1)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0x29);
	_jit_exe_w8(exe, _MODRM(MOD_RR, r64_1, r64_0));
}

// r64_0 <- r64_0 * r64_1
void _amd64_emit_imul_r64_r64(executable* exe, enu_register r64_0, enu_register r64_1)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0x0F);
	_jit_exe_w8(exe, 0xAF);
	_jit_exe_w8(exe, _MODRM(MOD_RR, r64_0, r64_1));
}

// Emits CQO i.e. sign extends RAX to RDX:RAX
void _amd64_emit_signextend_rax_rdx(executable* exe)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0x99);
}

// No remainder, just signed integer division
// RAX <- (RDX:RAX) / r64_0
void _amd64_emit_idiv_rax_r64(executable* exe, enu_register r64_0)
{
	_amd64_emit_signextend_rax_rdx(exe);

	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0xF7);
	_jit_exe_w8(exe, _MODRM(MOD_RR, 0x07, r64_0));
}

// Remainder of IDIV, signed integer division
// RAX <- (RDX:RAX) % r64_0
void _amd64_emit_mod_rax_r64(executable* exe, enu_register r64_0)
{
	_amd64_emit_signextend_rax_rdx(exe);

	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0xF7);
	_jit_exe_w8(exe, _MODRM(MOD_RR, 0x07, r64_0));

	_amd64_emit_mov_r64_r64(exe, REG_RAX, REG_RDX);
}


// reg64_0 <- (reg64_0 - imm32_1)
void _amd64_emit_sub_r64_imm32(executable* exe, enu_register r64_0, uint32_t imm32_1)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0x81);
	_jit_exe_w8(exe, _MODRM(MOD_RR, 5, r64_0));
	_jit_exe_w32(exe, imm32_1);
}

// Encodes SUB RSP, 0xDEADBEEF and returns the pointer to 0xDEADBEEF to be overwritten
// later by calculated offset
uint32_t* _amd64_emit_sub_rsp_imm32_placeholder(executable* exe)
{
	unsigned char* placeholder = NULL;

	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0x81);
	_jit_exe_w8(exe, _MODRM(MOD_RR, 5, REG_RSP));

	placeholder = exe->current_pos;

	_jit_exe_w32(exe, 0xDEADBEEF);

	return (uint32_t*)placeholder;
}

void _amd64_emit_int3(executable* exe)
{
	_jit_exe_w8(exe, 0xCC);
}

// CALL r64_0
void _amd64_emit_call_r64_near(executable* exe, enu_register r64_0)
{
	_jit_exe_w8(exe, 0xFF);
	_jit_exe_w8(exe, _MODRM(MOD_RR, 2, r64_0));
}

// CALL rel32
void _amd64_emit_call_rel32(executable* exe, uint32_t rel32_0)
{
	_jit_exe_w8(exe, 0xE8);
	_jit_exe_w32(exe, rel32_0);
}

void _amd64_util_emit_call_rel32_from_abs(executable* exe, unsigned char* abs_sym_entry)
{
	// Calculate base for call offset, it is start of next instruction
	// so we add 5B for this CALL instruction
	unsigned char* base = exe->current_pos + 5;

	int64_t offset = (int64_t)abs_sym_entry - (int64_t)base;
	
	uint32_t encoded_offset = (uint32_t)(int32_t)offset;
	_amd64_emit_call_rel32(exe, encoded_offset);
}

//void _amd64_emit_jmp_rel32(executable* exe, uint32_t offset)
//{
//	_jit_exe_w8(exe, 0xE9);
//	_jit_exe_w32(exe, offset);
//}

uint32_t* _amd64_util_emit_jmp_rel32_placeholder(executable* exe)
{
	_jit_exe_w8(exe, 0xE9);

	uint32_t* placeholder = exe->current_pos;
	_jit_exe_w32(exe, 0xDEADBEEF);

	return placeholder;
}

void _amd64_emit_test_rax_rax(executable* exe)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0x85);
	_jit_exe_w8(exe, _MODRM(MOD_RR, REG_RAX, REG_RAX));
}

typedef enum
{
	JCC_JZ_REL32 = 0x84,
	JCC_JNZ_REL32 = 0x85,
} enu_jcc_type;

// any of the Jcc instructions like JNZ, JZ, ...
//void _amd64_emit_jcc_rel32(executable* exe, enu_jcc_type jcc, uint32_t offset)
//{
//	_jit_exe_w8(exe, 0x0F);
//	_jit_exe_w8(exe, (uint8_t)jcc);
//	_jit_exe_w32(exe, offset);
//}

uint32_t* _amd64_util_emit_jcc_rel32_placeholder(executable* exe, enu_jcc_type jcc)
{
	_jit_exe_w8(exe, 0x0F);
	_jit_exe_w8(exe, (uint8_t)jcc);

	uint32_t* placeholder = exe->current_pos;
	_jit_exe_w32(exe, 0xDEADBEEF);

	return placeholder;
}

typedef enum
{
	SETCC_SETA = 0x97,
	SETCC_SETAE = 0x93,
	SETCC_SETB = 0x92,
	SETCC_SETBE = 0x96,
	SETCC_SETC = 0x92,
	SETCC_SETE = 0x94,
	SETCC_SETG = 0x9F,
	SETCC_SETGE = 0x9D,
	SETCC_SETL = 0x9C,
	SETCC_SETLE = 0x9E,
	SETCC_SETNA = 0x96,
	SETCC_SETNAE = 0x92,
	SETCC_SETNB = 0x93,
	SETCC_SETNBE = 0x97,
	SETCC_SETNC = 0x93,
	SETCC_SETNE = 0x95,
	SETCC_SETNG = 0x9E,
	SETCC_SETNGE = 0x9C,
	SETCC_SETNL = 0x9D,
	SETCC_SETNLE = 0x9F,
	SETCC_SETNO = 0x91,
	SETCC_SETNP = 0x9B,
	SETCC_SETNS = 0x99,
	SETCC_SETNZ = 0x95,
	SETCC_SETO = 0x90,
	SETCC_SETP = 0x9A,
	SETCC_SETPE = 0x9A,
	SETCC_SETPO = 0x9B,
	SETCC_SETS = 0x98,
	SETCC_SETZ = 0x94
} enu_setcc_type;

// CMP r64_0, r64_1
void _amd64_emit_cmp_r64_r64(executable* exe, enu_register r64_0, enu_register r64_1)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0x39);
	_jit_exe_w8(exe, _MODRM(MOD_RR, r64_1, r64_0));
}

// Emits SETcc r8
// e.g. SETL AL
void _amd64_emit_setcc_r8(executable* exe, enu_register r8_0, enu_setcc_type setcc)
{
	_jit_exe_w8(exe, 0x0F);
	_jit_exe_w8(exe, (uint8_t)setcc);
	_jit_exe_w8(exe, _MODRM(MOD_RR, 0, r8_0));
}

// MOVZX RAX, AL
void _amd64_emit_movzx_rax_al(executable* exe)
{
	// Using MOVZX r32, r/m8 instruction
	// because writing to r32 EAX automatically
	// zero-extends it to r64 RAX
	_jit_exe_w8(exe, 0x0F);
	_jit_exe_w8(exe, 0xB6);
	_jit_exe_w8(exe, _MODRM(MOD_RR, REG_EAX, REG_AL));
}

// RAX <- CMP r64_0, r64_1
void _amd64_emit_compare_set_rax_r64_r64(executable* exe, enu_register r64_0, enu_register r64_1, enu_setcc_type setcc)
{
	// Compare r64_0 to r64_1
	_amd64_emit_cmp_r64_r64(exe, r64_0, r64_1);

	// Set AL register to 1 or 0 depending
	// on the result and setcc parameter
	_amd64_emit_setcc_r8(exe, REG_AL, setcc);

	// 64bit zero extend AL into RAX per convetion
	_amd64_emit_movzx_rax_al(exe);
}

// r64_0 <- r64_0 && r64_1
void _amd64_emit_logic_and_r64_r64(executable* exe, enu_register r64_0, enu_register r64_1)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0x21);
	_jit_exe_w8(exe, _MODRM(MOD_RR, r64_1, r64_0));
}

// r64_0 <- r64_0 || r64_1
void _amd64_emit_logic_or_r64_r64(executable* exe, enu_register r64_0, enu_register r64_1)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0x09);
	_jit_exe_w8(exe, _MODRM(MOD_RR, r64_1, r64_0));
}

// r64_0 <- -r64_0
void _amd64_emit_arithmetic_negate_r64(executable* exe, enu_register r64_0)
{
	_jit_exe_w8(exe, _REX(1, 0, 0, 0));
	_jit_exe_w8(exe, 0xF7);
	_jit_exe_w8(exe, _MODRM(MOD_RR, 0x03, r64_0));
}

// RAX <- !RAX
void _amd64_emit_logic_not_rax(executable* exe)
{
	// TEST RAX, RAX
	_amd64_emit_test_rax_rax(exe);
	// If 0 set RAX to 1, else set RAX to 0
	_amd64_emit_setcc_r8(exe, REG_AL, SETCC_SETE);
	_amd64_emit_movzx_rax_al(exe);
}


// --------------------------------------------

void _jit_compile_statement(AstNode* tree, executable* exe);
void _jit_compile_expression(AstNode* tree, executable* exe);

// -----------

void _jit_compile_function_prologue(executable* exe)
{
	_amd64_emit_push_r64(exe, REG_RBP);
	_amd64_emit_mov_r64_r64(exe, REG_RBP, REG_RSP);
}

void _jit_compile_function_epilogue(executable* exe)
{
	_amd64_emit_mov_r64_r64(exe, REG_RSP, REG_RBP);
	_amd64_emit_pop_r64(exe, REG_RBP);
	_amd64_emit_ret(exe);

	// Visual padding to separate function at first glance
	// TODO: Function alignment?
	for (size_t i = 0; i < 10; i++)
	{
		_amd64_emit_int3(exe);
	}
}

void _jit_compile_numeric_expression(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	assert(tree->type == AST_NUM_EXPR);

	uint64_t imm64_0 = (uint64_t)tree->u.number.value; // TODO: Cast to uint64 for now
	_amd64_emit_mov_r64_imm64(exe, REG_RAX, imm64_0); // Store value in RAX (accumulator register)
}

void _jit_compile_identifier(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	assert(tree->type == AST_ID_EXPR);

	StringView id = tree->u.identifier.value;

	if (!exe->current_symbol)
	{
		LogError("[JIT] :: _jit_compile_identifier() - Cannot register global/unscoped variables! Id = [%.*s]\n",
			id.size,
			id.data);
		return; // TODO: Exit()
	}

	local* var = _jit_exe_get_local_variable(exe, id);
	if (!var)
	{
		var = _jit_exe_allocate_local_variable(exe, id);
		// TODO: Assign default value
	}

	assert(var);

	_amd64_util_emit_load_local(exe, REG_RAX, var->rbp_offset);
}

void _jit_compile_assignment(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	assert(tree->type == AST_ASSIGN_EXPR);

	assert(tree->u.assign.left->type == AST_ID_EXPR); // For now support only variable assignment
	StringView id = tree->u.assign.left->u.identifier.value;

	_jit_compile_expression(tree->u.assign.right, exe);
	// Result in RAX

	if (!exe->current_symbol)
	{
		LogError("[JIT] :: _jit_compile_assignment() - Cannot register global/unscoped variables! Id = [%.*s]\n",
			id.size,
			id.data);
		return; // TODO: Exit()
	}

	local* var = _jit_exe_get_local_variable(exe, id);
	if (!var)
	{
		var = _jit_exe_allocate_local_variable(exe, id);
		// TODO: Assign default value
	}

	assert(var);

	_amd64_util_emit_store_local(exe, REG_RAX, var->rbp_offset);
	
	// Same result propagated in RAX
}

void _jit_compile_binary_expression(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	assert(tree->type == AST_BINARY_EXPR);

	AstNode* left = tree->u.binary_expr.left;
	AstNode* right = tree->u.binary_expr.right;

	local* _l_right = _jit_exe_allocate_local_temporary_variable(exe);

	_jit_compile_expression(right, exe);
	// Result of the operation is kept in accumulator register (RAX)
	// Store it to a local variable
	_amd64_util_emit_store_local(exe, REG_RAX, _l_right->rbp_offset);

	_jit_compile_expression(left, exe);
	// Result of the operation is kept in accumulator register (RAX)

	// Load RHS to RCX
	_amd64_util_emit_load_local(exe, REG_RCX, _l_right->rbp_offset);


	LexTokenType op = tree->u.binary_expr.op;
	switch (op)
	{
	case TT_OP_ADD:
		_amd64_emit_add_r64_r64(exe, REG_RAX, REG_RCX);
		break;
	case TT_OP_SUB:
		_amd64_emit_sub_r64_r64(exe, REG_RAX, REG_RCX);
		break;
	case TT_OP_MUL:
		_amd64_emit_imul_r64_r64(exe, REG_RAX, REG_RCX);
		break;
	case TT_OP_DIV:
		_amd64_emit_idiv_rax_r64(exe, REG_RCX);
		break;
	case TT_OP_MOD:
		_amd64_emit_mod_rax_r64(exe, REG_RCX);
		break;
	case TT_OP_LT:
		_amd64_emit_compare_set_rax_r64_r64(exe, REG_RAX, REG_RCX, SETCC_SETL);
		break;
	case TT_OP_LTE:
		_amd64_emit_compare_set_rax_r64_r64(exe, REG_RAX, REG_RCX, SETCC_SETLE);
		break;
	case TT_OP_GT:
		_amd64_emit_compare_set_rax_r64_r64(exe, REG_RAX, REG_RCX, SETCC_SETG);
		break;
	case TT_OP_GTE:
		_amd64_emit_compare_set_rax_r64_r64(exe, REG_RAX, REG_RCX, SETCC_SETGE);
		break;
	case TT_OP_EQ:
		_amd64_emit_compare_set_rax_r64_r64(exe, REG_RAX, REG_RCX, SETCC_SETE);
		break;
	case TT_OP_NEQ:
		_amd64_emit_compare_set_rax_r64_r64(exe, REG_RAX, REG_RCX, SETCC_SETNE);
		break;
	case TT_OP_AND:
		_amd64_emit_logic_and_r64_r64(exe, REG_RAX, REG_RCX);
		break;
	case TT_OP_OR:
		_amd64_emit_logic_or_r64_r64(exe, REG_RAX, REG_RCX);
		break;
	default:
		LogError("JIT :: _jit_compile_binary_expression() - cannot handle operator [%d / %s]\n", op, GetLexTokenTypeString(op));
		break;
	}

	// Result of the operation is kept in accumulator register (RAX)
}

void _jit_compile_unary_expression(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	assert(tree->type == AST_UNARY_EXPR);

	AstNode* expr = tree->u.unary_expr.child;
	_jit_compile_expression(expr, exe);
	// Result of the operation is kept in accumulator register (RAX)


	LexTokenType op = tree->u.unary_expr.op;
	switch (op)
	{
	case TT_OP_NOT:
		_amd64_emit_logic_not_rax(exe);
		break;
	case TT_OP_SUB:
		_amd64_emit_arithmetic_negate_r64(exe, REG_RAX);
		break;
	default:
		LogError("JIT :: _jit_compile_unary_expression() - cannot handle operator [%d / %s]\n", op, GetLexTokenTypeString(op));
		break;
	}

	// Result of the operation is kept in accumulator register (RAX)
}

void _jit_compile_function_call_expression(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	assert(tree->type == AST_FN_CALL_EXPR);

	symbol* sym = _jit_exe_get_function_info(exe, tree->u.fn_call.symbol->u.string.value);
	if (!sym)
	{
		StringView id = tree->u.fn_call.symbol->u.string.value;
		LogError("[JIT] :: _jit_compile_function_call_expression() - could not find symbol [%.*s]\n",
			(int)id.size,
			id.data);
		// BREAK?
	}

	// We assume preallocated size for local vars up to now is aligned to 16B

	size_t argc = list_size(tree->u.fn_call.args);
	size_t arg_stack_space = 0;

	if (argc > 4)
	{
		// For each argument > 4 allocate 8B on stack and align to 16B
		arg_stack_space += (argc - 4) * 8 + ((argc % 2 != 0) ? 8 : 0 );
	}

	// TODO: Save volatile registers
	// Allocate 32B shadow space + > 4 args
	arg_stack_space += 32;
	_amd64_emit_sub_r64_imm32(exe, REG_RSP, arg_stack_space);

	// First of all, compile all arguments because they don't need 
	// to be simple literals and identifiers, they may be complex
	// expression that will clobber our argument registers.

	// List of local argument temporary variables in-order
	List* arg_locals = list_create();

	ListConstIterator* it = list_create_iterator(tree->u.fn_call.args);
	for (int i = 0;list_iterator_valid(it); list_iterator_advance(it), i++)
	{
		AstNode* arg = (AstNode*)list_iterator_get(it);

		local* temp = _jit_exe_allocate_local_temporary_variable(exe);

		ListNode* n = list_create_node(temp, NULL);
		list_push(arg_locals, n);

		// Function call can be any expression, value of it is now in RAX
		_jit_compile_expression(arg, exe);

		_amd64_util_emit_store_local(exe, REG_RAX, temp->rbp_offset);
	}
	list_free_iterator(it);

	// Load all argument values
	it = list_create_iterator(arg_locals);
	for (int i = 0;list_iterator_valid(it); list_iterator_advance(it), i++)
	{
		local* arg = list_iterator_get(it);
		assert(arg); // TODO: Throw error when variable doesn't exist

		switch (i)
		{
		case 0:
			_amd64_util_emit_load_local(exe, REG_RCX, arg->rbp_offset);
			break;

		case 1:
			_amd64_util_emit_load_local(exe, REG_RDX, arg->rbp_offset);
			break;

		case 2:
			_amd64_util_emit_load_local(exe, REG_R8, arg->rbp_offset);
			break;

		case 3:
			_amd64_util_emit_load_local(exe, REG_R9, arg->rbp_offset);
			break;

		default:
			// We must use RSP beacuse we don't know how many local vraibles do we have
			// at this point in this function so we cannot really orient relative to RBP
			// First argument comes after shadow space
			uint32_t rsp_offset = 32 + 8 * (i - 4);
			_amd64_util_emit_load_local(exe, REG_RAX, arg->rbp_offset);
			_amd64_util_emit_store_local_rsp(exe, REG_RAX, rsp_offset);
			break;
		}
	}
	list_free_iterator(it);

	list_free(arg_locals);

	// Use rel32 near call for local functions
	// and r64 far call for external functions
	if (sym->bLocal)
	{
		_amd64_util_emit_call_rel32_from_abs(exe, sym->sym_entry_point);
	}
	else
	{
		_amd64_emit_mov_r64_imm64(exe, REG_RAX, sym->sym_entry_point);
		_amd64_emit_call_r64_near(exe, REG_RAX);
	}

	// Restore shadow space
	_amd64_emit_add_r64_imm32(exe, REG_RSP, arg_stack_space);
	// TODO: Restore volatile registers
	
}

void _jit_compile_while_statement(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	assert(tree->type == AST_WHILE_STMT);

	// Tail-jumping loop implementation

	// First jump to condition
	uint32_t* p1 = _amd64_util_emit_jmp_rel32_placeholder(exe);
	unsigned char* rip1 = exe->current_pos;

	// Section: Loop Body
	unsigned char* _loop_body = exe->current_pos;
	_jit_compile_statement(tree->u.while_stmt.block, exe);

	// Section: Loop Condition, first instruction jumps to here
	unsigned char* _loop_test = exe->current_pos;
	_jit_compile_expression(tree->u.while_stmt.condition, exe);
	// Result in RAX
	_amd64_emit_test_rax_rax(exe);

	// JNZ _loop_body
	uint32_t* p2 = _amd64_util_emit_jcc_rel32_placeholder(exe, JCC_JNZ_REL32);
	uint32_t offset_to_body = OFFSET_32B(exe->current_pos, _loop_body);
	// If condition is true, jump back to Loop Body 
	*p2 = offset_to_body;
	 
	// Populate address for first jump to loop body
	*p1 = OFFSET_32B(rip1, _loop_test);
}

void _jit_compile_for_statement(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	assert(tree->type == AST_FOR_STMT);

	// Tail-jumping loop implementation

	// First emit initializer if exists
	if (tree->u.for_stmt.initial)
	{
		_jit_compile_expression(tree->u.for_stmt.initial, exe);
	}

	// Next jump to check
	uint32_t* p1 = _amd64_util_emit_jmp_rel32_placeholder(exe);
	unsigned char* rip1 = exe->current_pos;

	// Loop body
	unsigned char* _loop_body = exe->current_pos;
	_jit_compile_statement(tree->u.for_stmt.block, exe);

	// Loop iteration
	if (tree->u.for_stmt.next_action)
	{
		_jit_compile_expression(tree->u.for_stmt.next_action, exe);
	}

	// Loop condition
	unsigned char* _loop_test = exe->current_pos;
	if (tree->u.for_stmt.end_condition)
	{
		_jit_compile_expression(tree->u.for_stmt.end_condition, exe);
		_amd64_emit_test_rax_rax(exe);
		// If condition is true, jump back to _loop_body 
		uint32_t* p2 = _amd64_util_emit_jcc_rel32_placeholder(exe, JCC_JNZ_REL32);
		*p2 = OFFSET_32B(exe->current_pos, _loop_body);
	}
	else
	{
		// If no condition, loop forever (jump unconditionally)
		uint32_t* p2 = _amd64_util_emit_jmp_rel32_placeholder(exe);
		*p2 = OFFSET_32B(exe->current_pos, _loop_body);
	}

	*p1 = OFFSET_32B(rip1, _loop_test);
}

void _jit_compile_if_statement(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	assert(tree->type == AST_IF_STMT);

	assert(tree->u.if_stmt.condition);
	assert(tree->u.if_stmt.block_if);

	_jit_compile_expression(tree->u.if_stmt.condition, exe);
	_amd64_emit_test_rax_rax(exe);
	
	// Result of condition is in RAX
	uint32_t* p_if_false = _amd64_util_emit_jcc_rel32_placeholder(exe, JCC_JZ_REL32);
	unsigned char* rip_if_false = exe->current_pos;

	// Execute IF block on true
	_jit_compile_statement(tree->u.if_stmt.block_if, exe);
	uint32_t* p_if_end = _amd64_util_emit_jmp_rel32_placeholder(exe);
	unsigned char* rip_if_end = exe->current_pos;

	// If no else block, this is the end of if
	*p_if_false = OFFSET_32B(rip_if_false, exe->current_pos);
	if (tree->u.if_stmt.block_else)
	{
		_jit_compile_statement(tree->u.if_stmt.block_else, exe);
	}
	
	*p_if_end = OFFSET_32B(rip_if_end, exe->current_pos);
}

void _jit_compile_return_statement(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	assert(tree->type == AST_RET_STMT);

	if (tree->u.ret_stmt.expression)
	{
		_jit_compile_expression(tree->u.ret_stmt.expression, exe);
		// By convention, result of above expression is in RAX
	}
	else
	{
		// TODO: Maybe clear RAX register?
	}

	// Instead of returning, issue a jump to function's 
	// epilogue which handles cleanup including stack cleanup

	uint32_t* jmp_stub = _amd64_util_emit_jmp_rel32_placeholder(exe);
	uint32_t* jmp_base = exe->current_pos;

	// Assert we are in a function
	assert(exe->current_symbol);

	// Add pointer to rel jmp, will be populated later
	_jit_exe_register_return_point(exe, jmp_base, jmp_stub);
}

void _jit_compile_code_block_statement(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	assert(tree->type == AST_BLOCK_STMT);

	ListConstIterator* it = list_create_iterator(tree->u.block.statements);
	for (;list_iterator_valid(it); list_iterator_advance(it))
	{
		AstNode* stmt = (AstNode*)list_iterator_get(it);
		_jit_compile_statement(stmt, exe);
	}
	list_free_iterator(it);
}

// NOTE: By convention RAX register is used to store last expression's value
void _jit_compile_expression(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	//assert(tree->type == ???);

	switch (tree->type)
	{
	case AST_UNARY_EXPR: // Unary operation
		_jit_compile_unary_expression(tree, exe);
		break;
	case AST_BINARY_EXPR: // Binary operation, including logic operators
		_jit_compile_binary_expression(tree, exe);
		break;
	case AST_NUM_EXPR: // Numeric constant
		_jit_compile_numeric_expression(tree, exe);
		break;
	case AST_FN_CALL_EXPR: // Function Call
		_jit_compile_function_call_expression(tree, exe);
		break;
	case AST_ID_EXPR: // Variable/Symbol
		_jit_compile_identifier(tree, exe);
		break;
	case AST_ASSIGN_EXPR: // Assignment
		_jit_compile_assignment(tree, exe);
		break;
	default:
		LogError("JIT :: _jit_compile_expression() - cannot handle node type [%d / %s]\n", tree->type, GetAstNodeTypeString(tree->type));
		break;
	}
}

void _jit_compile_statement(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	//assert(tree->type == ???);

	switch (tree->type)
	{
	case AST_RET_STMT: // return (expression);
		_jit_compile_return_statement(tree, exe);
		break;
	case AST_WHILE_STMT: // While loop
		_jit_compile_while_statement(tree, exe);
		break;
	case AST_FOR_STMT: // For loop
		_jit_compile_for_statement(tree, exe);
		break;
	case AST_IF_STMT: // If/else block
		_jit_compile_if_statement(tree, exe);
		break;
	case AST_BLOCK_STMT: // Code block '{' ... '}'
		_jit_compile_code_block_statement(tree, exe);
		break;
	default:
		// Treat other types of expressions as statements,
		// ignoring their return value.
		_jit_compile_expression(tree, exe);
		break;
	}
}

void _jit_compile_local_function_definition(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	assert(tree->type == AST_FN_DEF_STMT);

	// Save current symbol
	symbol* old_sym = exe->current_symbol;

	exe->current_symbol = _jit_exe_register_symbol(exe, tree->u.fn_def.symbol->u.string.value);

	_jit_compile_function_prologue(exe);

	// Preallocate stack values for local varaibles (placeholder for size, populate later)
	uint32_t* local_prealloc_size_ptr = _amd64_emit_sub_rsp_imm32_placeholder(exe);
	
	// Create local variables for all arguments
	ListConstIterator* it = list_create_iterator(tree->u.fn_def.params);
	for (int i = 0;list_iterator_valid(it); list_iterator_advance(it), i++)
	{
		AstNode* arg = (AstNode*)list_iterator_get(it);
		assert(arg->type == AST_ID_EXPR);

		local* loc = _jit_exe_allocate_local_variable(exe, arg->u.identifier.value);
		assert(loc);

		switch (i)
		{
		case 0:
			_amd64_util_emit_store_local(exe, REG_RCX, loc->rbp_offset);
			break;

		case 1:
			_amd64_util_emit_store_local(exe, REG_RDX, loc->rbp_offset);
			break;

		case 2:
			_amd64_util_emit_store_local(exe, REG_R8, loc->rbp_offset);
			break;

		case 3:
			_amd64_util_emit_store_local(exe, REG_R9, loc->rbp_offset);
			break;

		default:
			// First argument comes after shadow space and old RBP
			uint32_t rbp_offset = 8 /* return address */ + 32 /* shadow space */ + 8 * (i - 4);
			// Keep in mind, rbp offset now is positive because it technically
			// lives in callers stack frame
			_amd64_emit_mov_r64_m64_disp32(exe, REG_RAX, REG_RBP, SIB_S_1, REG_SIB_NO_REG, rbp_offset);
			_amd64_util_emit_store_local(exe, REG_RAX, loc->rbp_offset);
			break;
		}
	}
	list_free_iterator(it);

	it = list_create_iterator(tree->u.fn_def.block->u.block.statements);
	for (;list_iterator_valid(it); list_iterator_advance(it))
	{
		AstNode* stmt = (AstNode*)list_iterator_get(it);
		_jit_compile_statement(stmt, exe);
	}
	list_free_iterator(it);

	// Whatever is last written in RAX will be returned
	// Should be last expression's (statement's) value
	uint32_t* fn_epilogue_addr = exe->current_pos;
	_jit_compile_function_epilogue(exe);

	// After compiling the function and registering all local variables,
	// calculate total size and replace placeholder in preallocation step
	// at the beginning of the function.
	size_t preallocated_locals_size = _jit_exe_get_size_of_local_variables(exe);

	// Before any function calls, we need 16-Byte aligned stack
	// In addition to preallocating size for local variables
	// add padding to align the stack to 16B.

	// Now we need to weatch out for stack modification.
	// Beware that any stack modifications must be undone or 
	// aligned to 16B before any function call

	size_t preallocated_aligned = (preallocated_locals_size + 8 /*RBP on stack*/);
	preallocated_aligned += ( 16 - (preallocated_aligned % 16)) % 16; // TODO: power of 2 trick

	*local_prealloc_size_ptr = (uint32_t)preallocated_aligned;

	// After everything is implemented, we need to address RETURN
	// statements. They are implemented so that each RETURN statement
	// in Mini-C doesn't return immediately, but jumps to the function
	// epilogue. Since those jumps are relative and only now we have all 
	// code emitted, only now can we calculate all those relative offsets
	// and rewrite those placeholders in JMP statements.
	_jit_exe_recalculate_return_jumps(exe, fn_epilogue_addr);

	// Restore old symbol
	exe->current_symbol = old_sym;
}

void _jit_compile_extern_function_declaration(AstNode* tree, executable* exe)
{
	assert(exe);
	assert(tree);
	assert(tree->type == AST_FN_EXT_DECL);

	(void)_jit_exe_register_extern_symbol(
		exe,
		tree->u.ext_fn_decl.symbol->u.string.value,
		tree->u.ext_fn_decl.library->u.string.value);
}

void _jit_compile_program(AstNode* tree, executable* exe)
{
	assert(tree->type == AST_S);

	// Generate functions before generating entry point for compiled program

	ListConstIterator* it = list_create_iterator(tree->u.program.function_definitions);
	for (;list_iterator_valid(it); list_iterator_advance(it))
	{
		AstNode* stmt = (AstNode*)list_iterator_get(it);
		if (stmt->type == AST_FN_DEF_STMT)
		{
			_jit_compile_local_function_definition(stmt, exe);
		}
		else if (stmt->type == AST_FN_EXT_DECL)
		{
			_jit_compile_extern_function_declaration(stmt, exe);
		}
		else
		{
			LogError("[JIT] :: _jit_compile_program() - Unknown AST tree node type in function declaration block! Type = [%d / %s]\n",
				stmt->type,
				GetAstNodeTypeString(stmt->type));
			return; // TODO: Exit()
		}
	}
	list_free_iterator(it);

	// -----------------
	// Generate entry point for the compiled program
	symbol* ep = _jit_exe_register_entry_point(exe); // Entry point starts here
	exe->current_symbol = ep;

	_jit_compile_function_prologue(exe);

	// Preallocate stack values for local varaibles (placeholder for size, populate later)
	uint32_t* local_prealloc_size_ptr = _amd64_emit_sub_rsp_imm32_placeholder(exe);

	it = list_create_iterator(tree->u.program.statements);
	for (;list_iterator_valid(it); list_iterator_advance(it))
	{
		AstNode* stmt = (AstNode*)list_iterator_get(it);
		_jit_compile_statement(stmt, exe);
	}
	list_free_iterator(it);


	// Whatever is last written in RAX will be returned
	// Should be last expression's (statement's) value
	uint32_t* fn_epilogue_addr = exe->current_pos;
	_jit_compile_function_epilogue(exe);

	// After compiling the function and registering all local variables,
	// calculate total size and replace placeholder in preallocation step
	// at the beginning of the function.
	size_t preallocated_locals_size = _jit_exe_get_size_of_local_variables(exe);

	// Before any function calls, we need 16-Byte aligned stack
	// In addition to preallocating size for local variables
	// add padding to align the stack to 16B.

	// Now we need to weatch out for stack modification.
	// Beware that any stack modifications must be undone or 
	// aligned to 16B before any function call

	size_t preallocated_aligned = (preallocated_locals_size + 8 /*RBP on stack*/);
	preallocated_aligned += (16 - (preallocated_aligned % 16)) % 16; // TODO: power of 2 trick

	*local_prealloc_size_ptr = (uint32_t)preallocated_aligned;

	// After everything is implemented, we need to address RETURN
	// statements. They are implemented so that each RETURN statement
	// in Mini-C doesn't return immediately, but jumps to the function
	// epilogue. Since those jumps are relative and only now we have all 
	// code emitted, only now can we calculate all those relative offsets
	// and rewrite those placeholders in JMP statements.
	_jit_exe_recalculate_return_jumps(exe, fn_epilogue_addr);
}


// --------------------------------------------

size_t JIT_compile(AstNode* tree, fn_compiled_entry* pp_entry_point)
{
	assert(tree);
	assert(pp_entry_point);
	// TODO: Allocate page from OS
	// for now just ordinary buffer
	executable* exe = _jit_exe_initialize();


	_jit_compile_program(tree, exe);
	_jit_exe_flush_instruction_cache(exe);

	_jit_exe_dump_symbol_table(exe);

	// TODO: Make page executable
	_jit_exe_dump_file(exe, "S:\\output.bin");
	
	fn_compiled_entry program_entry = (fn_compiled_entry)exe->entry_point;
	assert(program_entry);

	size_t size = exe->current_size;
	*pp_entry_point = program_entry;

	_jit_exe_free(exe);

	return size; //TODO: Return ptr to compiled function
}

void JIT_release(fn_compiled_entry fn_address)
{
	// TODO: Release OS page
}