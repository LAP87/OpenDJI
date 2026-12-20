/* FUN_6110a594 @ 0x6110a594 */

undefined4 FUN_6110a594(int param_1,int param_2,uint param_3,int param_4,int param_5)

{
  int iVar1;
  undefined4 uVar2;
  char *pcVar3;
  int iVar4;
  uint uVar5;
  uint uVar6;
  uint uVar7;
  char local_1a4 [16];
  char acStack_194 [16];
  char acStack_184 [16];
  undefined1 local_174 [16];
  undefined1 auStack_164 [16];
  char local_154 [16];
  undefined1 auStack_144 [15];
  undefined1 local_135;
  undefined1 local_134 [32];
  undefined1 auStack_114 [244];
  
  FUN_61108834(local_134,0,0x20);
  FUN_61108834(local_1a4,0,0x10);
  FUN_61108834(acStack_194,0,0x10);
  FUN_61108834(acStack_184,0,0x10);
  FUN_61108834(local_174,0,0x10);
  FUN_61108834(auStack_164,0,0x10);
  FUN_61108834(local_154,0,0x10);
  FUN_61108834(auStack_144,0,0x10);
  local_135 = 0x87;
  if ((param_4 == 0) || ((param_5 != 0x10 && (param_5 != 0x20)))) {
    uVar2 = 0xffffffff;
  }
  else if (param_2 == 0) {
    uVar2 = 0xfffffffe;
  }
  else if (param_1 == 0) {
    uVar2 = 0xfffffffd;
  }
  else {
    for (iVar4 = 0; iVar4 != param_5; iVar4 = iVar4 + 1) {
      local_134[iVar4] = *(undefined1 *)(param_4 + iVar4);
    }
    iVar4 = iVar4 << 3;
    iVar1 = FUN_61109750(local_134,iVar4,auStack_114);
    if (iVar1 == 0) {
      FUN_611099cc(auStack_164,local_154,auStack_114);
      if (local_154[0] < '\0') {
        FUN_6110a574(local_154,local_1a4);
        FUN_6110a560(local_1a4,auStack_144,local_1a4);
      }
      else {
        FUN_6110a574(local_154,local_1a4);
      }
      if (local_1a4[0] < '\0') {
        FUN_6110a574(local_1a4,acStack_194);
        FUN_6110a560(acStack_194,auStack_144,acStack_194);
      }
      else {
        FUN_6110a574(local_1a4,acStack_194);
      }
      if ((param_3 & 0xf) == 0) {
        if (param_3 == 0) {
          iVar4 = FUN_61109750(local_134,iVar4,auStack_114);
          if (iVar4 != 0) {
            return 0xfffffffa;
          }
          local_174[0] = 0x80;
          pcVar3 = acStack_194;
        }
        else {
          iVar4 = FUN_61109750(local_134,iVar4,auStack_114);
          if (iVar4 != 0) {
            return 0xfffffffb;
          }
          uVar6 = (param_3 >> 4) - 1;
          for (uVar7 = 0; uVar7 < uVar6; uVar7 = uVar7 + 1) {
            FUN_6110a560(param_2 + uVar7 * 0x10,acStack_184,local_174);
            FUN_611099cc(local_174,acStack_184,auStack_114);
          }
          FUN_6110a560(param_2 + uVar6 * 0x10,acStack_184,local_174);
          pcVar3 = local_1a4;
        }
      }
      else {
        iVar4 = FUN_61109750(local_134,iVar4,auStack_114);
        if (iVar4 != 0) {
          return 0xfffffff9;
        }
        for (uVar7 = 0; uVar7 != param_3 >> 4; uVar7 = uVar7 + 1) {
          FUN_6110a560(uVar7 * 0x10 + param_2,acStack_184,local_174);
          FUN_611099cc(local_174,acStack_184,auStack_114);
        }
        uVar6 = 0;
        do {
          uVar5 = uVar6;
          local_174[uVar5] = *(undefined1 *)(param_2 + uVar7 * 0x10 + uVar5);
          uVar6 = uVar5 + 1;
        } while (uVar6 != (param_3 & 0xf));
        local_174[uVar6] = 0x80;
        for (iVar4 = uVar5 + 2; iVar4 != 0x10; iVar4 = iVar4 + 1) {
          local_174[iVar4] = 0;
        }
        FUN_6110a560(local_174,acStack_194,local_174);
        pcVar3 = acStack_184;
      }
      FUN_6110a560(local_174,pcVar3,local_174);
      FUN_611099cc(local_174,param_1,auStack_114);
      uVar2 = 0;
    }
    else {
      uVar2 = 0xfffffffc;
    }
  }
  return uVar2;
}

