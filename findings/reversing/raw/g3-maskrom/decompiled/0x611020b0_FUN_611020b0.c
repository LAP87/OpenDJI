/* FUN_611020b0 @ 0x611020b0 */

void FUN_611020b0(void)

{
  int iVar1;
  
  iVar1 = *DAT_611020d4;
  FUN_61102050(DAT_611020d8);
  *(undefined4 *)(iVar1 + 0x14) = 0;
  *(uint *)(iVar1 + 0x20) = *(uint *)(iVar1 + 0x20) | 0x10;
  enableIRQinterrupts();
  FUN_61101e98();
  do {
    FUN_61100b94();
  } while( true );
}

