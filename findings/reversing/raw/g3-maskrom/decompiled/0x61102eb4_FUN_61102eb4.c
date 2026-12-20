/* FUN_61102eb4 @ 0x61102eb4 */

undefined4 FUN_61102eb4(int param_1)

{
  int iVar1;
  int iVar2;
  int local_14;
  
  iVar2 = 0;
  do {
    local_14 = *(int *)(param_1 + iVar2 * 4);
    iVar1 = FUN_61102c90(iVar2);
    if (iVar1 != 0) {
      return 0xffffffff;
    }
    iVar2 = iVar2 + 1;
  } while (iVar2 != 0x40);
  iVar2 = 0;
  while ((iVar2 - 0x20U < 5 ||
         (FUN_61102c98(iVar2,&local_14), local_14 == *(int *)(param_1 + iVar2 * 4)))) {
    iVar2 = iVar2 + 1;
    if (iVar2 == 0x40) {
      return 0;
    }
  }
  return 0xfffffffe;
}

