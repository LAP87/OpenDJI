/* FUN_6110be30 @ 0x6110be30 */

uint * FUN_6110be30(uint *param_1)

{
  int iVar1;
  int iVar2;
  uint *puVar3;
  uint uVar4;
  uint *puVar5;
  uint *puVar6;
  
  FUN_6110be20();
  iVar1 = DAT_6110beb0;
  uVar4 = param_1[2];
  puVar5 = *(uint **)(DAT_6110beb0 + 0x30);
  *(uint *)(DAT_6110beb0 + 8) = *(int *)(DAT_6110beb0 + 8) + uVar4;
  iVar2 = DAT_6110beb0;
  do {
    puVar3 = (uint *)(DAT_6110beb0 + 0x2c);
    if (puVar5 == (uint *)(iVar1 + 0x2c)) {
      *param_1 = *(uint *)(DAT_6110beb0 + 0x2c);
      param_1[1] = (uint)puVar5;
      *(uint **)(*(int *)(iVar2 + 0x2c) + 4) = param_1;
      *(uint **)(iVar2 + 0x2c) = param_1;
LAB_6110be74:
      puVar6 = (uint *)*param_1;
      if ((puVar6 != puVar3) && (puVar6 != (uint *)0x0)) {
        if (param_1 == (uint *)((int)puVar6 + puVar6[2])) {
          puVar6[2] = puVar6[2] + uVar4;
          FUN_6110be0c(param_1);
          param_1 = puVar6;
        }
      }
      if ((puVar5 != (uint *)0x0) && (puVar5 == (uint *)((int)param_1 + param_1[2]))) {
        param_1[2] = param_1[2] + puVar5[2];
        FUN_6110be0c(puVar5);
      }
      FUN_61101bc0(DAT_6110beb4);
      return param_1;
    }
    if (param_1 < puVar5) {
      *param_1 = *puVar5;
      param_1[1] = (uint)puVar5;
      *(uint **)(*puVar5 + 4) = param_1;
      *puVar5 = (uint)param_1;
      goto LAB_6110be74;
    }
    puVar5 = (uint *)puVar5[1];
  } while( true );
}

