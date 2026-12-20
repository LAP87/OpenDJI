/* FUN_6110970c @ 0x6110970c */

int FUN_6110970c(int param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4)

{
  int *piVar1;
  int iVar2;
  char *pcVar3;
  
  piVar1 = DAT_6110974c;
  if ((param_1 == 0) && (param_1 = *DAT_6110974c, param_1 == 0)) {
    return 0;
  }
  iVar2 = FUN_611096aa(param_1,param_2,param_3,param_4,param_4);
  if (*(char *)(param_1 + iVar2) == '\0') {
    *piVar1 = 0;
    return 0;
  }
  pcVar3 = (char *)FUN_6110966c(param_1 + iVar2,param_2);
  if ((pcVar3 != (char *)0x0) && (*pcVar3 != '\0')) {
    *pcVar3 = '\0';
    pcVar3 = pcVar3 + 1;
  }
  *piVar1 = (int)pcVar3;
  return param_1 + iVar2;
}

