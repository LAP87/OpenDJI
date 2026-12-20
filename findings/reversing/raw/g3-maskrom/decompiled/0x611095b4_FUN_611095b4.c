/* FUN_611095b4 @ 0x611095b4 */

int FUN_611095b4(int param_1,int param_2,int param_3,undefined4 param_4)

{
  int iVar1;
  int iVar2;
  uint uVar3;
  
  iVar1 = FUN_61109652(param_1,param_3,param_3,param_4,param_4);
  if (param_3 == 0) {
    iVar2 = FUN_61109622(param_2);
  }
  else {
    for (uVar3 = 0; (uVar3 < param_3 - 1U && (*(char *)(param_2 + uVar3) != '\0'));
        uVar3 = uVar3 + 1) {
      *(char *)(param_1 + iVar1 + uVar3) = *(char *)(param_2 + uVar3);
    }
    *(undefined1 *)(param_1 + iVar1 + uVar3) = 0;
    iVar2 = FUN_61109622(param_2 + uVar3);
    iVar2 = iVar2 + uVar3;
  }
  return iVar2 + iVar1;
}

