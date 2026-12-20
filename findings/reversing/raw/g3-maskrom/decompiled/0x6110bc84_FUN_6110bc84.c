/* FUN_6110bc84 @ 0x6110bc84 */

undefined4 FUN_6110bc84(undefined4 param_1,int param_2,undefined4 param_3)

{
  undefined4 uVar1;
  uint *puVar2;
  uint *puVar3;
  int iVar4;
  undefined4 uVar5;
  undefined4 *puVar6;
  undefined4 uVar7;
  undefined4 uVar8;
  int iVar9;
  
  uVar8 = param_1;
  iVar9 = param_2;
  if (param_2 == 0x11) {
    iVar4 = FUN_611006b4();
    if (iVar4 != 0) {
      FUN_611070e8(0xffffffff,DAT_6110bd7c);
    }
    *DAT_6110bd80 = 2;
  }
  iVar4 = FUN_6110bb70(param_1);
  uVar5 = DAT_6110bdc4;
  puVar2 = DAT_6110bdb0;
  if (iVar4 != 0) {
    FUN_611070e8(0xffffffff,DAT_6110bd84);
    return 0xffffffff;
  }
  uVar7 = 0;
  switch(param_2) {
  case 0xb:
    FUN_611075a8(DAT_6110bd88);
    uVar1 = DAT_6110bd94;
    uVar5 = DAT_6110bd90;
    puVar6 = DAT_6110bd8c;
    *DAT_6110bd8c = DAT_6110bd90;
    uVar7 = 1;
    puVar6[1] = 1;
    FUN_611070e8(1,uVar1,uVar5,puVar6,uVar8,iVar9,param_3);
    FUN_61100f4c(1,0xf0000000,0xffffffff);
    uVar8 = 0;
    FUN_61100bb8(0x400,0,0,0,0);
  case 10:
    puVar2 = DAT_6110bd9c;
    *DAT_6110bd98 = 0;
    puVar3 = DAT_6110bda0;
    *puVar2 = ~*DAT_6110bda0 | 0x10;
    puVar3[-1] = *puVar3 | 0x10;
    uVar5 = DAT_6110bda8;
    puVar6 = DAT_6110bda4;
    *DAT_6110bda4 = 0;
    break;
  default:
    goto switchD_6110bcc4_caseD_c;
  case 0x11:
    *DAT_6110bdac = 0;
    puVar3 = DAT_6110bdb4;
    *puVar2 = ~*DAT_6110bdb4 | 0x10;
    puVar3[-1] = *puVar3 | 0x10;
    uVar5 = DAT_6110bdbc;
    puVar6 = DAT_6110bdb8;
    *DAT_6110bdb8 = 0;
    break;
  case 0x14:
    *DAT_6110bdc0 = 2;
    FUN_611070e8(1,uVar5);
    *DAT_6110bdc8 = 2;
    goto LAB_6110bd70;
  }
  FUN_611070e8(1,uVar5,puVar6,0,uVar8,iVar9,param_3);
LAB_6110bd70:
  FUN_611075a8(DAT_6110bd88);
switchD_6110bcc4_caseD_c:
  return uVar7;
}

