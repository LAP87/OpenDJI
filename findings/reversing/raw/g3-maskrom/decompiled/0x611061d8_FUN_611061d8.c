/* FUN_611061d8 @ 0x611061d8 */

undefined4 FUN_611061d8(undefined2 *param_1)

{
  int *piVar1;
  undefined1 uVar2;
  int iVar3;
  undefined4 uVar4;
  undefined4 *puVar5;
  int iVar6;
  undefined4 local_34;
  int local_30;
  undefined2 local_2c;
  int local_28;
  undefined4 local_24;
  int local_20;
  undefined4 local_1c;
  
  iVar3 = FUN_611086ec(0x2c);
  piVar1 = DAT_61106430;
  *DAT_61106430 = iVar3;
  if (iVar3 != 0) {
    FUN_61108834(iVar3,0,0x2c);
    iVar3 = *piVar1;
    uVar4 = FUN_6110870c(0x20,0x200);
    *(undefined4 *)(iVar3 + 0x18) = uVar4;
    iVar3 = *piVar1;
    if (*(int *)(iVar3 + 0x18) != 0) {
      uVar4 = FUN_6110870c(0x20,0x200);
      iVar6 = *piVar1;
      *(undefined4 *)(iVar3 + 0x1c) = uVar4;
      if (*(int *)(iVar6 + 0x1c) != 0) {
        *(undefined4 *)(iVar6 + 0x14) = 1;
        *(undefined4 *)(iVar6 + 0x10) = 0x10001;
        *(undefined4 *)(iVar6 + 0xc) = 0;
        if (*(code **)(*(int *)(param_1 + 10) + 0xc) != (code *)0x0) {
          (**(code **)(*(int *)(param_1 + 10) + 0xc))();
        }
        local_34 = 0x49000000;
        local_30 = FUN_6110870c(0x1000,0x1000);
        if (local_30 != 0) {
          local_2c = 0x1000;
          local_28 = *piVar1;
          local_24 = DAT_6110644c;
          local_1c = DAT_61106450;
          local_20 = local_28;
          thunk_FUN_61106850();
          iVar3 = FUN_61104d8c(&local_34);
          if (iVar3 != 0) {
            *(int *)*DAT_61106430 = iVar3;
            if ((code *)**(undefined4 **)(param_1 + 10) != (code *)0x0) {
              (*(code *)**(undefined4 **)(param_1 + 10))();
            }
            FUN_61105d84(iVar3,1);
            FUN_61105d08(iVar3);
            FUN_61105d84(iVar3,0);
            if (*(code **)(*(int *)(param_1 + 10) + 8) != (code *)0x0) {
              (**(code **)(*(int *)(param_1 + 10) + 8))();
            }
            FUN_611056f4(iVar3);
            iVar3 = *piVar1;
            puVar5 = (undefined4 *)FUN_611060d6(3,0,4,3);
            if (puVar5 != (undefined4 *)0x0) {
              *(undefined1 *)((int)puVar5 + 0xe) = 9;
              *(undefined1 *)((int)puVar5 + 0xf) = 4;
              *puVar5 = *(undefined4 *)(iVar3 + 8);
              *(undefined4 **)(iVar3 + 8) = puVar5;
            }
            iVar3 = *piVar1;
            puVar5 = (undefined4 *)FUN_611060d6(1,0,0x12,1);
            if (puVar5 != (undefined4 *)0x0) {
              *(undefined1 *)((int)puVar5 + 0xe) = 0;
              *(undefined1 *)(puVar5 + 4) = 0;
              *(undefined1 *)((int)puVar5 + 0x11) = 0;
              *(undefined1 *)((int)puVar5 + 0x12) = 0;
              *(undefined1 *)((int)puVar5 + 0xf) = 2;
              *(undefined1 *)((int)puVar5 + 0x13) = 0x40;
              *(char *)(puVar5 + 5) = (char)*param_1;
              *(char *)((int)puVar5 + 0x15) = (char)((ushort)*param_1 >> 8);
              *(char *)((int)puVar5 + 0x16) = (char)param_1[1];
              *(char *)((int)puVar5 + 0x17) = (char)((ushort)param_1[1] >> 8);
              *(char *)(puVar5 + 6) = (char)param_1[2];
              *(char *)((int)puVar5 + 0x19) = (char)((ushort)param_1[2] >> 8);
              uVar2 = FUN_61106174(iVar3,*(undefined4 *)(param_1 + 4));
              *(undefined1 *)((int)puVar5 + 0x1a) = uVar2;
              uVar2 = FUN_61106174(iVar3,*(undefined4 *)(param_1 + 6));
              *(undefined1 *)((int)puVar5 + 0x1b) = uVar2;
              uVar2 = FUN_61106174(iVar3,*(undefined4 *)(param_1 + 8));
              *(undefined1 *)(puVar5 + 7) = uVar2;
              *(undefined1 *)((int)puVar5 + 0x1d) = 1;
              *puVar5 = *(undefined4 *)(iVar3 + 8);
              *(undefined4 **)(iVar3 + 8) = puVar5;
            }
            iVar3 = *piVar1;
            puVar5 = (undefined4 *)FUN_611060d6(1,0,0x12,2);
            if (puVar5 != (undefined4 *)0x0) {
              *(undefined1 *)((int)puVar5 + 0xe) = 0;
              *(undefined1 *)(puVar5 + 4) = 0;
              *(undefined1 *)((int)puVar5 + 0x11) = 0;
              *(undefined1 *)((int)puVar5 + 0x12) = 0;
              *(undefined1 *)((int)puVar5 + 0xf) = 3;
              *(undefined1 *)((int)puVar5 + 0x13) = 9;
              *(char *)(puVar5 + 5) = (char)*param_1;
              *(char *)((int)puVar5 + 0x15) = (char)((ushort)*param_1 >> 8);
              *(char *)((int)puVar5 + 0x16) = (char)param_1[1];
              *(char *)((int)puVar5 + 0x17) = (char)((ushort)param_1[1] >> 8);
              *(char *)(puVar5 + 6) = (char)param_1[2];
              *(char *)((int)puVar5 + 0x19) = (char)((ushort)param_1[2] >> 8);
              uVar2 = FUN_61106174(iVar3,*(undefined4 *)(param_1 + 4));
              *(undefined1 *)((int)puVar5 + 0x1a) = uVar2;
              uVar2 = FUN_61106174(iVar3,*(undefined4 *)(param_1 + 6));
              *(undefined1 *)((int)puVar5 + 0x1b) = uVar2;
              uVar2 = FUN_61106174(iVar3,*(undefined4 *)(param_1 + 8));
              *(undefined1 *)(puVar5 + 7) = uVar2;
              *(undefined1 *)((int)puVar5 + 0x1d) = 1;
              *puVar5 = *(undefined4 *)(iVar3 + 8);
              *(undefined4 **)(iVar3 + 8) = puVar5;
            }
            iVar3 = *piVar1;
            puVar5 = (undefined4 *)FUN_611060d6(0xf,0,0xf,2);
            if (puVar5 != (undefined4 *)0x0) {
              *(undefined1 *)((int)puVar5 + 0x11) = 10;
              *(undefined1 *)(puVar5 + 3) = 5;
              *(undefined1 *)((int)puVar5 + 0x12) = 0x10;
              *(undefined1 *)((int)puVar5 + 0xd) = 0xf;
              *(undefined1 *)((int)puVar5 + 0xe) = 0xf;
              *(undefined1 *)((int)puVar5 + 0xf) = 0;
              *(undefined1 *)(puVar5 + 4) = 1;
              *(undefined1 *)((int)puVar5 + 0x13) = 3;
              *(undefined1 *)(puVar5 + 5) = 0;
              *(undefined1 *)((int)puVar5 + 0x15) = 0xf;
              *(undefined1 *)((int)puVar5 + 0x16) = 0;
              *(undefined1 *)((int)puVar5 + 0x17) = 1;
              *(undefined1 *)(puVar5 + 6) = 0;
              *(undefined1 *)((int)puVar5 + 0x19) = 0;
              *(undefined1 *)((int)puVar5 + 0x1a) = 0;
              *puVar5 = *(undefined4 *)(iVar3 + 8);
              *(undefined4 **)(iVar3 + 8) = puVar5;
            }
            return 0;
          }
        }
      }
    }
  }
                    /* WARNING: Subroutine does not return */
  FUN_61107094();
}

