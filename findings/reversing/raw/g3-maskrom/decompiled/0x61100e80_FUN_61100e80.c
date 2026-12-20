/* FUN_61100e80 @ 0x61100e80 */

void FUN_61100e80(undefined4 param_1)

{
  undefined4 *puVar1;
  
  puVar1 = DAT_61100e94;
  disableIRQinterrupts();
  *DAT_61100e94 = param_1;
  FUN_61101f24();
  *puVar1 = 0;
  enableIRQinterrupts();
  return;
}

