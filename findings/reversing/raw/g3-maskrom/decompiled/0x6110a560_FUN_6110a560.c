/* FUN_6110a560 @ 0x6110a560 */

void FUN_6110a560(int param_1,int param_2,int param_3)

{
  int iVar1;
  
  iVar1 = 0;
  do {
    *(byte *)(param_3 + iVar1) = *(byte *)(param_1 + iVar1) ^ *(byte *)(param_2 + iVar1);
    iVar1 = iVar1 + 1;
  } while (iVar1 != 0x10);
  return;
}

