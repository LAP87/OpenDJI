/* FUN_6110a574 @ 0x6110a574 */

void FUN_6110a574(int param_1,int param_2)

{
  int iVar1;
  
  iVar1 = 0;
  do {
    *(char *)(param_2 + iVar1) =
         *(char *)(param_1 + iVar1) * '\x02' - (*(char *)(param_1 + iVar1 + 1) >> 7);
    iVar1 = iVar1 + 1;
  } while (iVar1 != 0xf);
  *(char *)(param_2 + 0xf) = *(char *)(param_1 + 0xf) << 1;
  return;
}

