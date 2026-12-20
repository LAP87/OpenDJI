/* FUN_6110106c @ 0x6110106c */

/* WARNING: Control flow encountered bad instruction data */
/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

void FUN_6110106c(undefined4 param_1,int param_2,undefined4 param_3,undefined4 param_4)

{
  undefined4 *puVar1;
  undefined4 *puVar2;
  int iVar3;
  int extraout_r2;
  char cVar4;
  undefined8 uVar5;
  
  FUN_61109434(s_device_command_failed__61110496 + 0x1b);
  FUN_61107090(0x6110ddc4);
  _DAT_61118484 = param_1;
  _DAT_61118488 = param_2;
  _DAT_6111848c = param_3;
  _DAT_61118490 = param_4;
  FUN_61101fe0();
  FUN_61100fe0(1,0xffff);
  FUN_61100acc();
  puVar1 = DAT_61101134;
  puVar2 = DAT_61101130;
  FUN_61100fe0(0x10000,DAT_6110112c);
  FUN_611070e8(1,DAT_61101138);
  FUN_61100298();
  do {
    FUN_61100fe0(0x20000,DAT_6110113c);
    FUN_611070e8(1,DAT_61101140);
    FUN_61100040();
    FUN_61100fe0(0x30000,DAT_61101144);
    FUN_611086d8();
    for (; cVar4 = SBORROW4((int)puVar2,(int)puVar1), puVar2 != puVar1; puVar2 = puVar2 + 1) {
      (*(code *)*puVar2)();
    }
    FUN_61100fe0(0x40000,DAT_61101148);
    FUN_61101b0c();
    FUN_61100fe0(0x60000,DAT_6110114c);
    puVar2 = (undefined4 *)FUN_61101e74(DAT_61101154,DAT_61101150,0,0x10,0x1000);
    FUN_611022a4();
    FUN_61101edc(puVar2);
    uVar5 = FUN_611020b0();
    *(short *)((int)uVar5 + 0x24) = (short)puVar2;
    *(int *)(extraout_r2 + 0x10) = (int)((ulonglong)uVar5 >> 0x20);
    iVar3 = param_2 << 0x12;
    *(int *)(extraout_r2 + 0x10) = iVar3;
  } while (iVar3 == 0 || iVar3 < 0 != (bool)cVar4);
  *(int *)(extraout_r2 + 0x10) = (int)uVar5;
                    /* WARNING: Bad instruction - Truncating control flow here */
  halt_baddata();
}

