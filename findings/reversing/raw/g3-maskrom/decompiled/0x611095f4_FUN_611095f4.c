/* FUN_611095f4 @ 0x611095f4 */

int FUN_611095f4(int param_1,int param_2,int param_3)

{
  int iVar1;
  uint uVar2;
  
  if (param_3 == 0) {
    iVar1 = FUN_61109622(param_2);
    return iVar1;
  }
  for (uVar2 = 0; (uVar2 < param_3 - 1U && (*(char *)(param_2 + uVar2) != '\0')); uVar2 = uVar2 + 1)
  {
    *(char *)(param_1 + uVar2) = *(char *)(param_2 + uVar2);
  }
  *(undefined1 *)(param_1 + uVar2) = 0;
  iVar1 = FUN_61109622(param_2 + uVar2);
  return iVar1 + uVar2;
}

