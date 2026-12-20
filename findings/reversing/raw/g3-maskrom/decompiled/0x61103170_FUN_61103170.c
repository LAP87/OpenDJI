/* FUN_61103170 @ 0x61103170 */

void FUN_61103170(int param_1)

{
  int iVar1;
  
  iVar1 = *DAT_61103188;
  if (*DAT_61103188 == 0) {
    *DAT_61103188 = param_1;
    return;
  }
  while (*(int *)(iVar1 + 0x18) != 0) {
    iVar1 = *(int *)(iVar1 + 0x18);
  }
  *(int *)(iVar1 + 0x18) = param_1;
  return;
}

