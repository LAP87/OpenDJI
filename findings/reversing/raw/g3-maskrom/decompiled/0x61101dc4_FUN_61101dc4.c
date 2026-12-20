/* FUN_61101dc4 @ 0x61101dc4 */

int FUN_61101dc4(int param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4,
                undefined4 param_5,int param_6,undefined4 param_7)

{
  undefined4 uVar1;
  int iVar2;
  int *piVar3;
  int iVar4;
  uint uVar5;
  undefined4 local_24;
  
  iVar2 = param_1;
  local_24 = param_2;
  if (param_1 == 0) {
    param_1 = FUN_611086ec(0x78);
    uVar5 = 4;
    if (param_1 != 0) goto LAB_61101de8;
LAB_61101de2:
    param_1 = 0;
  }
  else {
    uVar5 = 0;
LAB_61101de8:
    FUN_61101c54(param_1,param_2);
    uVar1 = DAT_61101e68;
    *(undefined4 *)(param_1 + 0x14) = param_5;
    iVar4 = param_1 + 0x4c;
    *(undefined4 *)(param_1 + 0x3c) = param_3;
    *(undefined4 *)(param_1 + 0x40) = param_4;
    *(undefined4 *)(param_1 + 0x18) = 0;
    *(undefined4 *)(param_1 + 0x24) = 0;
    *(undefined4 *)(param_1 + 0x28) = 0;
    *(undefined4 *)(param_1 + 0x44) = 0;
    *(undefined4 *)(param_1 + 0x48) = uVar1;
    *(int *)(param_1 + 0x4c) = iVar4;
    *(int *)(param_1 + 0x50) = iVar4;
    *(undefined4 *)(param_1 + 0x54) = 0;
    if (param_6 == 0) {
      iVar2 = FUN_6110870c(0x10,param_7,iVar4,0,iVar2);
      *(int *)(param_1 + 0x34) = iVar2;
      if (iVar2 == 0) {
        if ((int)(uVar5 << 0x1d) < 0) {
          thunk_FUN_6110c008(param_1);
        }
        goto LAB_61101de2;
      }
      uVar5 = uVar5 | 2;
    }
    else {
      *(int *)(param_1 + 0x34) = param_6;
    }
    *(undefined4 *)(param_1 + 0x38) = param_7;
    *(uint *)(param_1 + 0x20) = uVar5;
    FUN_61100e98(param_1);
    FUN_61101d18(&local_24);
    iVar2 = DAT_61101e6c;
    piVar3 = *(int **)(DAT_61101e6c + 4);
    *(int *)(param_1 + 4) = DAT_61101e6c;
    *(int **)(param_1 + 8) = piVar3;
    *piVar3 = param_1 + 4;
    *(int *)(iVar2 + 4) = param_1 + 4;
    *DAT_61101e70 = 0;
    FUN_61101d10(local_24);
  }
  return param_1;
}

