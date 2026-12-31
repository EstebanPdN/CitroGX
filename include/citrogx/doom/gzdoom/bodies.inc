// Optional GZDoom 4.7 port adapter. Include once in vmexec.cpp, after the
// arithmetic and ABI helpers and before selecting any runtime executor.
#include <citrogx/doom/native.hpp>

namespace lodnative
{
struct Context : VMExec_Unchecked
{
	VMFrame *f;
	const VMRegisters reg;
	VMScriptFunction *sfunc;
	const VMOP *code;
	VMReturn *ret;
	int numret;
	const int *konstd;
	const double *konstf;
	const FString *konsts;
	const FVoidObj *konsta;
	unsigned current = 0;

	Context(VMFrame *frame, VMScriptFunction *script, VMReturn *returns, int count)
		: f(frame), reg(frame), sfunc(script), code(script->Code), ret(returns), numret(count),
		  konstd(script->KonstD), konstf(script->KonstF), konsts(script->KonstS), konsta(script->KonstA) {}

#undef CMPJMP
#define CMPJMP(condition) return (condition) == (a & CMP_CHECK)
#define LOD_ZS_METHODS
#include "lod_zs_native.inc"
#undef LOD_ZS_METHODS
#undef CMPJMP
};

using Entry = citrogx::doom::Body<Context>;
#include "lod_zs_native.inc"

int FindBody(const VMScriptFunction *script)
{
	return citrogx::doom::findBody(entries, opcodes, controls,
		{OP_JMP, OP_CALL, OP_CALL_K}, unsigned(script->CodeSize),
		[script](unsigned i) { return script->Code[i].word; });
}

int Run(VMFunction *func, VMValue *params, int numparams, VMReturn *ret, int numret)
{
	auto *script = static_cast<VMScriptFunction *>(func);
	numret = citrogx::doom::resultCapacity(ret, numret);
	if (numparams != script->NumArgs || numret < 0 || (numparams && !params))
		ThrowAbortException(X_OTHER, "Invalid arguments for %s", func->PrintableName.GetChars());
	++VMCalls[0];
	auto *f = GlobalVMStack.AllocFrame(script);
	struct Release { ~Release() { GlobalVMStack.PopFrame(); } } release;
	VMFillParams(params, f, numparams);
	Context context(f, script, ret, numret);
	try
	{
		return entries[script->NativeReturnOperand].run(context);
	}
	catch (CVMAbortException &err)
	{
		err.MaybePrintMessage();
		err.stacktrace.AppendFormat("Called from %s at %s, line %d\n", script->PrintableName.GetChars(),
			script->SourceFileName.GetChars(), script->PCToLine(script->Code + context.current));
		throw;
	}
}
}

JitFuncPtr BindCompiledScript(VMScriptFunction *script)
{
	const int body = lodnative::FindBody(script);
	if (body < 0) return nullptr;
	script->NativeReturnOperand = body;
	return lodnative::Run;
}
