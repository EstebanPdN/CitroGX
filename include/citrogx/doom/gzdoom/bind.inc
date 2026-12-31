// Optional GZDoom 4.7 port adapter. Include once in vmframe.cpp.
// VMScriptFunction must declare BindNativeBody() and have a signed 16-bit
// NativeReturnOperand field available for the lifetime of the script.
#include <citrogx/doom/native.hpp>

namespace
{
// These callbacks implement complete, single-result functions. The binding
// step decodes the instruction once, including the mapping from typed VM
// registers to the flat argument array. Neither entry path needs a VM frame.
constexpr int ImmediateInt = -1;

template<int Kind>
int NativeReturn(VMFunction *func, VMValue *params, int numparams, VMReturn *ret, int numret)
{
	auto *script = static_cast<VMScriptFunction *>(func);
	// Preserve the engine's argument checks for calls outside the bound ABI.
	numret = citrogx::doom::resultCapacity(ret, numret);
	if (numparams != script->NumArgs || numret < 0 || (numparams && !params))
		ThrowAbortException(X_OTHER, "Invalid arguments for %s", func->PrintableName.GetChars());
	VMCalls[0]++;
	if (Kind == REGT_NIL || numret == 0) return 0;
	assert(ret != nullptr);
	const int i = script->NativeReturnOperand;
	if constexpr (Kind == ImmediateInt) ret->SetInt(i);
	else if constexpr (Kind == REGT_INT) ret->SetInt(params[i].i);
	else if constexpr (Kind == REGT_FLOAT) ret->SetFloat(params[i].f);
	else if constexpr (Kind == REGT_POINTER) ret->SetPointer(params[i].a);
	else if constexpr (Kind == REGT_STRING)
	{
		// Copy before writing in case the caller also passed its result slot.
		const FString value = params[i].s();
		ret->SetString(value);
	}
	else if constexpr (Kind == (REGT_FLOAT | REGT_MULTIREG2))
	{
		const double value[] = { params[i].f, params[i+1].f };
		ret->SetVector2(value);
	}
	else if constexpr (Kind == (REGT_FLOAT | REGT_MULTIREG3))
	{
		const double value[] = { params[i].f, params[i+1].f, params[i+2].f };
		ret->SetVector(value);
	}
	else if constexpr (Kind == (REGT_KONST | REGT_INT)) ret->SetInt(script->KonstD[i]);
	else if constexpr (Kind == (REGT_KONST | REGT_FLOAT)) ret->SetFloat(script->KonstF[i]);
	else if constexpr (Kind == (REGT_KONST | REGT_STRING)) ret->SetString(script->KonstS[i]);
	else if constexpr (Kind == (REGT_KONST | REGT_POINTER)) ret->SetPointer(script->KonstA[i].v);
	else if constexpr (Kind == (REGT_KONST | REGT_FLOAT | REGT_MULTIREG2)) ret->SetVector2(script->KonstF+i);
	else if constexpr (Kind == (REGT_KONST | REGT_FLOAT | REGT_MULTIREG3)) ret->SetVector(script->KonstF+i);
	return 1;
}

template<int Type>
JitFuncPtr BindReturnValue(VMScriptFunction *script, const VMOP &op, int constantCount, int registerCount)
{
	constexpr int width = (Type & REGT_MULTIREG3) ? 3 : (Type & REGT_MULTIREG2) ? 2 : 1;
	if (op.b & REGT_KONST)
	{
		if (op.c + width > constantCount) return nullptr;
		script->NativeReturnOperand = op.c;
		return NativeReturn<Type | REGT_KONST>;
	}
	if (op.c + width > registerCount || !script->RegTypes) return nullptr;
	const int i = citrogx::doom::argumentSlot(script->RegTypes, script->NumArgs,
		Type & REGT_TYPE, op.c, width);
	if (i < 0) return nullptr;
	script->NativeReturnOperand = i;
	return NativeReturn<Type>;
}

JitFuncPtr BindNativeReturn(VMScriptFunction *script)
{
	if (!script->Code || script->CodeSize != 1 || script->ExtraSpace || script->SpecialInits.Size()
		|| (script->NumArgs && !script->RegTypes))
		return nullptr;
	const VMOP &op = script->Code[0];
	if (op.a != RET_FINAL) return nullptr;
	if (op.op == OP_RETI)
	{
		script->NativeReturnOperand = op.i16;
		return NativeReturn<ImmediateInt>;
	}
	if (op.op != OP_RET) return nullptr;
	if (op.b == REGT_NIL) return NativeReturn<REGT_NIL>;
	switch (op.b & ~REGT_KONST)
	{
	case REGT_INT: return BindReturnValue<REGT_INT>(script, op, script->NumKonstD, script->NumRegD);
	case REGT_FLOAT: return BindReturnValue<REGT_FLOAT>(script, op, script->NumKonstF, script->NumRegF);
	case REGT_STRING: return BindReturnValue<REGT_STRING>(script, op, script->NumKonstS, script->NumRegS);
	case REGT_POINTER: return BindReturnValue<REGT_POINTER>(script, op, script->NumKonstA, script->NumRegA);
	case REGT_FLOAT | REGT_MULTIREG2:
		return BindReturnValue<REGT_FLOAT | REGT_MULTIREG2>(script, op, script->NumKonstF, script->NumRegF);
	case REGT_FLOAT | REGT_MULTIREG3:
		return BindReturnValue<REGT_FLOAT | REGT_MULTIREG3>(script, op, script->NumKonstF, script->NumRegF);
	default: return nullptr;
	}
}
}

void VMScriptFunction::BindNativeBody()
{
	// ScriptCall is shared by VMCall and generated calls from other scripts.
	// Resolve the return operand or body index before publishing the callback.
	extern JitFuncPtr BindCompiledScript(VMScriptFunction *);
	if (VarFlags & VARF_Abstract) return;
	if (!Code || CodeSize <= 0 || (NumArgs && !RegTypes))
	{
		I_FatalError("Incomplete native script %s", PrintableName.GetChars());
		return;
	}
	auto native = BindNativeReturn(this);
	if (!native) native = BindCompiledScript(this);
	if (!native)
	{
		I_FatalError("No native code for %s (%d instructions)", PrintableName.GetChars(), CodeSize);
		return;
	}
	ScriptCall = native;
}
