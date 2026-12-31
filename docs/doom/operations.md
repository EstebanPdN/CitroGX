# Native operation inventory

[Integration guide](README.md) · [ZScript compiler](../../tools/doom/zscript.py) · [ACS compiler](../../tools/doom/acs.py)

These tables describe the fixed Legend of Doom 3DS E5 package. Counts are static instruction occurrences. An occurrence in a loop can execute many times. ZScript and DECORATE share a compiler, so they share one count. The 10 ARM layout variants do not count as additional source functions.

## ZScript and DECORATE

148 distinct operations, 74,429 instructions.

| Family | Operation names | Occurrences | Native implementation |
|---|---|---:|---|
| Load constants and frame data | `LI`, `LK`, `LKF`, `LKS`, `LKP`, `LK_R`, `LKS_R`, `LKP_R`, `LFP` | 5,186 | Read the immediate, constant pool or extra frame storage. |
| Read integer fields | `LB`, `LBU`, `LBU_R`, `LH`, `LHU`, `LW`, `LW_R`, `LBIT` | 4,255 | Use the declared width, sign and bit mask. |
| Read typed fields | `LSP`, `LDP`, `LDP_R`, `LS`, `LS_R`, `LV2`, `LV3`, `LP`, `LP_R`, `LO`, `LO_R` | 5,036 | Load floats, strings, vectors and pointers. Preserve object read barriers. |
| Write fields | `SB`, `SH`, `SW`, `SBIT`, `SSP`, `SDP`, `SS`, `SV2`, `SV3`, `SP`, `SO` | 2,388 | Write through the target field offset. Preserve object write barriers. |
| Move values | `MOVE`, `MOVEA`, `MOVEF`, `MOVES`, `MOVEV2`, `MOVEV3` | 1,260 | Copy within the appropriate register bank. |
| Convert and guard | `CAST`, `CASTB`, `CLSS`, `META`, `DYNCASTC_K`, `DYNCASTC_R`, `DYNCAST_K`, `DYNCAST_R`, `BOUND`, `BOUND_R`, `SCOPE` | 1,837 | Use target class metadata, type checks, range checks and scope rules. |
| Integer arithmetic | `ABS`, `ADDI`, `ADD_RK`, `ADD_RR`, `SUB_KR`, `SUB_RK`, `SUB_RR`, `MUL_RK`, `MUL_RR`, `DIV_KR`, `DIV_RK`, `DIV_RR`, `MOD_RK`, `MOD_RR`, `NEG`, `MIN_RK`, `MIN_RR`, `MAX_RK`, `MAX_RR` | 2,147 | Use integer arithmetic and engine error handling. |
| Bit operations | `NOT`, `AND_RK`, `AND_RR`, `OR_RK`, `OR_RR`, `XOR_RK`, `XOR_RR`, `SLL_KR`, `SLL_RI`, `SLL_RR`, `SRA_RI`, `SRA_RR`, `SRL_RI` | 1,048 | Preserve arithmetic and logical shifts. |
| Floating point | `ADDF_RK`, `ADDF_RR`, `SUBF_KR`, `SUBF_RK`, `SUBF_RR`, `MULF_RK`, `MULF_RR`, `DIVF_KR`, `DIVF_RK`, `DIVF_RR`, `MINF_RK`, `MINF_RR`, `MAXF_RK`, `MAXF_RR`, `ATAN2`, `FLOP` | 1,099 | Use native arithmetic and the math helpers for the selected operation. |
| Vectors | `ADDV2_RR`, `ADDV3_RR`, `SUBV2_RR`, `SUBV3_RR`, `MULVF2_RR`, `MULVF3_RR`, `DIVVF2_RK`, `DIVVF2_RR`, `DIVVF3_RR`, `DOTV2_RR`, `LENV2`, `LENV3` | 70 | Operate on consecutive components. |
| Address arithmetic | `ADDA_RK`, `ADDA_RR` | 3,307 | Compute target addresses from base pointers and offsets. |
| Strings | `CONCAT`, `LENS` | 103 | Use the engine string operations. |
| Branches | `JMP`, `TEST`, `TESTN` | 8,492 | Emit local C++ labels and conditional jumps. |
| Comparisons | `EQ_K`, `EQ_R`, `EQA_K`, `EQA_R`, `EQF_K`, `EQF_R`, `EQV2_R`, `EQV3_R`, `LE_RK`, `LE_RR`, `LEF_RK`, `LEF_RR`, `LT_RK`, `LT_RR`, `LTF_RK`, `LTF_RR`, `LTU_RR`, `CMPS` | 5,597 | Generate the true and false edges from the comparison and the following jump. |
| Calls | `PARAM`, `PARAMI`, `CALL`, `CALL_K`, `VTBL` | 26,589 | Pass typed arguments and invoke a native engine function or a bound script body. |
| Returns | `RESULT`, `RET` | 6,015 | Pass result locations as descriptors. Bind simple returns to direct callbacks. |

## Compact ACS

55 distinct operations, 984 instructions.

| Family | Operation names | Occurrences | Native implementation |
|---|---|---:|---|
| Stack | `PUSHBYTE`, `PUSH2BYTES`, `PUSH3BYTES`, `PUSH4BYTES`, `PUSHNUMBER`, `DROP` | 348 | Generate pushes with immediate operands and checked stack effects. |
| Storage | `ASSIGNGLOBALVAR`, `ASSIGNMAPARRAY`, `ASSIGNMAPVAR`, `ASSIGNSCRIPTARRAY`, `ASSIGNSCRIPTVAR`, `PUSHGLOBALVAR`, `PUSHMAPARRAY`, `PUSHMAPVAR`, `PUSHSCRIPTARRAY`, `PUSHSCRIPTVAR` | 253 | Read and write script, map and global storage. |
| Integer and logic | `ADD`, `ANDLOGICAL`, `ORLOGICAL`, `NEGATELOGICAL`, `UNARYMINUS`, `EQ`, `NE`, `LT`, `GT` | 51 | Apply native operations to stack values. |
| Flow and suspension | `GOTO`, `IFNOTGOTO`, `DELAY`, `TERMINATE` | 78 | Branch to checked labels, persist the continuation or finish the script. |
| Calls and line specials | `CALLFUNC`, `LSPEC1`, `LSPEC2`, `LSPEC3` | 47 | Invoke the engine with the encoded argument count. A script can continue in a later tick after a line special. |
| Players and inventory | `PLAYERNUMBER`, `CHECKINVENTORY`, `TAKEINVENTORY` | 11 | Query the player or modify inventory using the engine API. |
| Geometry and actors | `GETACTORX`, `GETACTORY`, `GETACTORZ`, `SETACTORPOSITION`, `GETSECTORFLOORZ`, `CHECKACTORFLOORTEXTURE`, `CHANGEFLOOR`, `CHANGESKY`, `SETLINEBLOCKING`, `SETLINETEXTURE` | 40 | Use native sector, actor and line operations. |
| Interface and sound | `BEGINPRINT`, `ENDHUDMESSAGEBOLD`, `MOREHUDMESSAGE`, `PRINTNUMBER`, `PRINTSTRING`, `SAVESTRING`, `SETFONT`, `SETMUSIC`, `TAGSTRING` | 156 | Build strings and messages and select existing resources. |

The ACS compiler also accepts `NOP` and `IFGOTO`. Neither occurs in this package. The ZScript compiler rejects indirect jumps and unsupported exception instructions. Run the converter again for each new package and check its own coverage report.
