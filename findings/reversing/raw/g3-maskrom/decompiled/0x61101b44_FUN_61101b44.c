/* FUN_61101b44 @ 0x61101b44 */

int FUN_61101b44(int param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4)

{
  int *piVar1;
  undefined4 *puVar2;
  int iVar3;
  int iVar4;
  undefined4 local_1c;
  
  piVar1 = DAT_61101bb4;
  local_1c = param_4;
  if (*DAT_61101bb4 == *(int *)(param_1 + 4)) {
                    /* WARNING: Subroutine does not return */
    FUN_61107094();
  }
  iVar4 = param_1;
  FUN_61101a0a(&local_1c);
  puVar2 = DAT_61101bbc;
  *DAT_61101bbc = 1;
  iVar3 = *(int *)(param_1 + 8) + 1;
  *(int *)(param_1 + 8) = iVar3;
  if (iVar3 < 2) {
    iVar4 = 0;
  }
  else {
    iVar4 = FUN_611020dc(param_1 + 0xc,param_2,iVar3,puVar2,iVar4);
    if (iVar4 < 0) {
      if (iVar4 == -0xd) {
        *(int *)(param_1 + 8) = *(int *)(param_1 + 8) + -1;
      }
      goto LAB_61101ba2;
    }
  }
  *(int *)(param_1 + 4) = *piVar1;
LAB_61101ba2:
  *puVar2 = 0;
  FUN_611019de(local_1c);
  return iVar4;
}

