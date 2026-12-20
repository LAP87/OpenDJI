/* FUN_61108834 @ 0x61108834 */

uint * FUN_61108834(uint *param_1,uint param_2,uint param_3)

{
  bool bVar1;
  uint *puVar2;
  uint *puVar3;
  uint uVar4;
  int iVar5;
  int iVar6;
  uint uVar7;
  
  if (param_3 != 0) {
    puVar3 = param_1;
    uVar4 = param_3;
    if (0xf < (int)param_3) {
      puVar2 = param_1;
      if (((uint)param_1 & 7) != 0) {
        iVar5 = 8 - ((uint)param_1 & 7);
        param_3 = param_3 - iVar5;
        do {
          iVar6 = iVar5 + -1;
          puVar2 = (uint *)((int)puVar3 + 1);
          *(char *)puVar3 = (char)param_2;
          bVar1 = 0 < iVar5;
          puVar3 = puVar2;
          iVar5 = iVar6;
        } while (iVar6 != 0 && bVar1);
      }
      param_2 = param_2 & 0xff | (param_2 & 0xff) << 8;
      param_2 = param_2 | param_2 << 0x10;
      uVar4 = param_3 >> 3;
      do {
        uVar7 = uVar4 - 1;
        puVar3 = puVar2 + 2;
        *puVar2 = param_2;
        puVar2[1] = param_2;
        bVar1 = 0 < (int)uVar4;
        puVar2 = puVar3;
        uVar4 = uVar7;
      } while (uVar7 != 0 && bVar1);
      uVar4 = param_3 & 7;
      if ((param_3 & 7) == 0) {
        return param_1;
      }
    }
    do {
      uVar7 = uVar4 - 1;
      *(char *)puVar3 = (char)param_2;
      bVar1 = 0 < (int)uVar4;
      puVar3 = (uint *)((int)puVar3 + 1);
      uVar4 = uVar7;
    } while (uVar7 != 0 && bVar1);
  }
  return param_1;
}

