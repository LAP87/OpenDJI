/* FUN_61100b98 @ 0x61100b98 */

void FUN_61100b98(void)

{
  bool bVar1;
  
  disableIRQinterrupts();
  bVar1 = (bool)isCurrentModePrivileged();
  if (bVar1) {
    getCurrentExceptionNumber();
  }
  return;
}

