/* FUN_61101fe0 @ 0x61101fe0 */

void FUN_61101fe0(void)

{
  int *piVar1;
  int iVar2;
  int iVar3;
  int iVar4;
  undefined4 uVar5;
  int iVar6;
  int *piVar7;
  undefined4 in_r3;
  int iVar8;
  
  iVar2 = DAT_61102034;
  iVar8 = 0;
  do {
    iVar6 = iVar2 + iVar8;
    *(int *)(iVar6 + 4) = iVar6;
    *(int *)(iVar8 + iVar2) = iVar6;
    uVar5 = DAT_61102040;
    iVar4 = DAT_6110203c;
    iVar3 = DAT_61102038;
    iVar8 = iVar8 + 8;
  } while (iVar8 != 0x100);
  *(int *)(DAT_6110203c + 4) = DAT_6110203c;
  *(int *)iVar4 = iVar4;
  FUN_61101c54(iVar3,uVar5,iVar6,0x100,in_r3);
  *(undefined4 *)(iVar3 + 0x14) = 0x1f;
  *(undefined4 *)(iVar3 + 0x18) = 2;
  *(undefined4 *)(iVar3 + 0x20) = 1;
  piVar7 = *(int **)(iVar4 + 4);
  *(undefined4 *)(iVar3 + 0x48) = DAT_61102044;
  *(int *)(iVar3 + 0x4c) = iVar3 + 0x4c;
  *(int *)(iVar3 + 0x50) = iVar3 + 0x4c;
  *(undefined4 *)(iVar3 + 0x54) = 0;
  *(int **)(iVar3 + 8) = piVar7;
  piVar1 = (int *)(iVar3 + 4);
  *piVar1 = iVar4;
  *piVar7 = (int)piVar1;
  *(int **)(iVar4 + 4) = piVar1;
  *DAT_61102048 = iVar3;
  return;
}

