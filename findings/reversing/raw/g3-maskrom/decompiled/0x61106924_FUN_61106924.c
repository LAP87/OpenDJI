/* FUN_61106924 @ 0x61106924 */

void FUN_61106924(int param_1,undefined4 param_2,int param_3,int param_4,int param_5,uint param_6)

{
  uint uVar1;
  uint uVar2;
  int iVar3;
  uint uVar4;
  uint uVar5;
  
  uVar1 = param_3 + 0xfffU & 0xfffff000;
  uVar4 = param_4 + param_3 & 0xfffff000;
  uVar5 = uVar4 - uVar1;
  uVar2 = uVar5 >> 0xc;
  FUN_61101b20();
  if ((param_5 == 0) || (param_6 < uVar2)) {
    for (; uVar5 = uVar4 - uVar1, uVar1 - param_3 < uVar2; uVar1 = uVar1 + 0x1000) {
      uVar2 = uVar2 - 1;
    }
    iVar3 = param_3 + (uVar2 + 3 & 0xfffffffc);
    uVar4 = uVar1 - iVar3;
    param_5 = param_3;
    if ((int)uVar4 < 0x40) goto LAB_6110698e;
  }
  else {
    uVar4 = uVar1 - param_3;
    iVar3 = param_3;
    param_3 = param_5;
    if (uVar4 < 0x40) goto LAB_6110698e;
  }
  *(int *)(param_1 + 0x30) = iVar3;
  *(uint *)(param_1 + 0x34) = uVar4;
  param_3 = param_5;
LAB_6110698e:
  *(undefined4 *)(param_1 + 0x1c) = param_2;
  *(int *)(param_1 + 0x24) = param_3;
  FUN_61108834(param_3,0,uVar2,uVar4,param_4);
  *(uint *)(param_1 + 0x20) = uVar2;
  *(uint *)(param_1 + 0x28) = uVar1;
  *(uint *)(param_1 + 0x2c) = uVar5;
  return;
}

