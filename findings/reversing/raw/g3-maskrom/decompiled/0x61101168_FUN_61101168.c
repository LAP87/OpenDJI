/* FUN_61101168 @ 0x61101168 */

void FUN_61101168(undefined4 param_1,undefined4 param_2)

{
  undefined4 *puVar1;
  undefined4 uVar2;
  int iVar3;
  undefined4 *puVar4;
  undefined4 *puVar5;
  bool bVar6;
  
  puVar5 = DAT_611011c8;
  for (puVar4 = DAT_611011c4; puVar1 = DAT_611011c8, puVar4 != puVar5; puVar4 = puVar4 + 5) {
    if ((code *)puVar4[1] != (code *)0x0) {
      (*(code *)puVar4[1])(puVar4);
    }
  }
  for (puVar5 = DAT_611011c4; puVar5 != puVar1; puVar5 = puVar5 + 5) {
    if ((puVar5[2] != 0) && (-1 < (int)(puVar5[3] << 0x1f))) {
      iVar3 = puVar5[3] << 0x1e;
      bVar6 = iVar3 < 0;
      if (bVar6) {
        iVar3 = puVar5[4];
      }
      if (!bVar6) {
        iVar3 = 0x1000;
      }
      uVar2 = FUN_61101e74(*puVar5,DAT_611011cc,puVar5,0x10,iVar3,param_2);
      FUN_611022a4();
      FUN_61101edc(uVar2);
    }
  }
  FUN_61101164();
  return;
}

