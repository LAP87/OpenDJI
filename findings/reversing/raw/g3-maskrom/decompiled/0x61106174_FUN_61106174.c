/* FUN_61106174 @ 0x61106174 */

undefined1 FUN_61106174(int param_1,undefined1 *param_2,undefined4 param_3,undefined4 param_4)

{
  undefined1 uVar1;
  int iVar2;
  undefined4 *puVar3;
  int iVar4;
  undefined1 *puVar5;
  undefined1 *puVar6;
  uint uVar7;
  
  uVar7 = *(uint *)(param_1 + 0x14);
  if ((uVar7 < 0x100) && (param_2 != (undefined1 *)0x0)) {
    iVar2 = FUN_61109622(param_2);
    iVar4 = (iVar2 + 1) * 2;
    if ((iVar4 - 2U < 0xfe) &&
       (puVar3 = (undefined4 *)FUN_611060d6(3,uVar7,iVar4,3,param_4), puVar3 != (undefined4 *)0x0))
    {
      *(int *)(param_1 + 0x14) = *(int *)(param_1 + 0x14) + 1;
      puVar6 = param_2 + iVar2;
      puVar5 = (undefined1 *)((int)puVar3 + 0xe);
      for (; param_2 != puVar6; param_2 = param_2 + 1) {
        uVar1 = *param_2;
        puVar5[1] = 0;
        *puVar5 = uVar1;
        puVar5 = puVar5 + 2;
      }
      uVar1 = *(undefined1 *)(puVar3 + 1);
      *puVar3 = *(undefined4 *)(param_1 + 8);
      *(undefined4 **)(param_1 + 8) = puVar3;
      return uVar1;
    }
  }
  return 0;
}

