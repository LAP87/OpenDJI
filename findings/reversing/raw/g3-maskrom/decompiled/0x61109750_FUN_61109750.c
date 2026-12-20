/* FUN_61109750 @ 0x61109750 */

undefined4 FUN_61109750(byte *param_1,uint param_2,uint *param_3)

{
  uint *puVar1;
  int iVar2;
  int iVar3;
  int iVar4;
  uint uVar5;
  uint uVar6;
  
  if ((param_1 == (byte *)0x0) || (param_3 == (uint *)0x0)) {
    return 0xffffffff;
  }
  if (((param_2 & 0xffffffbf) != 0x80) && (param_2 != 0x100)) {
    return 0xfffffffe;
  }
  if (param_2 == 0x80) {
    uVar5 = 10;
  }
  else if (param_2 == 0xc0) {
    uVar5 = 0xc;
  }
  else {
    uVar5 = 0xe;
  }
  param_3[0x3c] = uVar5;
  *param_3 = ((uint)param_1[1] << 0x10 | (uint)*param_1 << 0x18) ^ (uint)param_1[3] |
             (uint)param_1[2] << 8;
  param_3[1] = ((uint)param_1[5] << 0x10 | (uint)param_1[4] << 0x18) ^ (uint)param_1[7] |
               (uint)param_1[6] << 8;
  param_3[2] = ((uint)param_1[9] << 0x10 | (uint)param_1[8] << 0x18) ^ (uint)param_1[0xb] |
               (uint)param_1[10] << 8;
  param_3[3] = ((uint)param_1[0xd] << 0x10 | (uint)param_1[0xc] << 0x18) ^ (uint)param_1[0xf] |
               (uint)param_1[0xe] << 8;
  iVar3 = DAT_611099c8;
  iVar2 = DAT_611099c4;
  if (param_2 == 0x80) {
    iVar4 = 0;
    while( true ) {
      uVar5 = param_3[3];
      puVar1 = (uint *)(iVar4 + iVar2);
      iVar4 = iVar4 + 4;
      uVar6 = *param_3 ^ *puVar1 ^ *(uint *)(iVar3 + (uVar5 & 0xff) * 4) & 0xff00 ^
              (uint)*(byte *)(iVar3 + (uVar5 >> 0x18) * 4) ^
              *(uint *)(iVar3 + ((uVar5 & 0xffffff) >> 0x10) * 4) & 0xff000000 ^
              *(uint *)(iVar3 + ((uVar5 & 0xffff) >> 8) * 4) & 0xff0000;
      param_3[4] = uVar6;
      uVar6 = uVar6 ^ param_3[1];
      param_3[5] = uVar6;
      uVar6 = uVar6 ^ param_3[2];
      param_3[6] = uVar6;
      param_3[7] = uVar5 ^ uVar6;
      if (iVar4 == 0x28) break;
      param_3 = param_3 + 4;
    }
  }
  else {
    param_3[4] = ((uint)param_1[0x11] << 0x10 | (uint)param_1[0x10] << 0x18) ^ (uint)param_1[0x13] |
                 (uint)param_1[0x12] << 8;
    param_3[5] = ((uint)param_1[0x15] << 0x10 | (uint)param_1[0x14] << 0x18) ^ (uint)param_1[0x17] |
                 (uint)param_1[0x16] << 8;
    iVar3 = DAT_611099c8;
    iVar2 = DAT_611099c4;
    if (param_2 == 0xc0) {
      iVar4 = 0;
      while( true ) {
        uVar5 = param_3[5];
        puVar1 = (uint *)(iVar4 + iVar2);
        iVar4 = iVar4 + 4;
        uVar6 = *param_3 ^ *puVar1 ^ *(uint *)(iVar3 + (uVar5 & 0xff) * 4) & 0xff00 ^
                (uint)*(byte *)(iVar3 + (uVar5 >> 0x18) * 4) ^
                *(uint *)(iVar3 + ((uVar5 & 0xffffff) >> 0x10) * 4) & 0xff000000 ^
                *(uint *)(iVar3 + ((uVar5 & 0xffff) >> 8) * 4) & 0xff0000;
        param_3[6] = uVar6;
        uVar6 = uVar6 ^ param_3[1];
        param_3[7] = uVar6;
        uVar6 = uVar6 ^ param_3[2];
        param_3[8] = uVar6;
        uVar6 = uVar6 ^ param_3[3];
        param_3[9] = uVar6;
        if (iVar4 == 0x20) break;
        uVar6 = uVar6 ^ param_3[4];
        param_3[10] = uVar6;
        param_3[0xb] = uVar5 ^ uVar6;
        param_3 = param_3 + 6;
      }
    }
    else {
      param_3[6] = ((uint)param_1[0x19] << 0x10 | (uint)param_1[0x18] << 0x18) ^ (uint)param_1[0x1b]
                   | (uint)param_1[0x1a] << 8;
      param_3[7] = ((uint)param_1[0x1d] << 0x10 | (uint)param_1[0x1c] << 0x18) ^ (uint)param_1[0x1f]
                   | (uint)param_1[0x1e] << 8;
      iVar3 = DAT_611099c8;
      iVar2 = DAT_611099c4;
      if (param_2 == 0x100) {
        iVar4 = 0;
        while( true ) {
          uVar6 = param_3[7];
          puVar1 = (uint *)(iVar4 + iVar2);
          iVar4 = iVar4 + 4;
          uVar5 = *param_3 ^ *puVar1 ^ *(uint *)(iVar3 + (uVar6 & 0xff) * 4) & 0xff00 ^
                  (uint)*(byte *)(iVar3 + (uVar6 >> 0x18) * 4) ^
                  *(uint *)(iVar3 + ((uVar6 & 0xffffff) >> 0x10) * 4) & 0xff000000 ^
                  *(uint *)(iVar3 + ((uVar6 & 0xffff) >> 8) * 4) & 0xff0000;
          param_3[8] = uVar5;
          uVar5 = uVar5 ^ param_3[1];
          param_3[9] = uVar5;
          uVar5 = uVar5 ^ param_3[2];
          param_3[10] = uVar5;
          uVar5 = uVar5 ^ param_3[3];
          param_3[0xb] = uVar5;
          if (iVar4 == 0x1c) break;
          uVar5 = param_3[4] ^
                  *(uint *)(iVar3 + (uVar5 >> 0x18) * 4) & 0xff000000 ^
                  (uint)*(byte *)(iVar3 + (uVar5 & 0xff) * 4) ^
                  *(uint *)(iVar3 + ((uVar5 & 0xffffff) >> 0x10) * 4) & 0xff0000 ^
                  *(uint *)(iVar3 + ((uVar5 & 0xffff) >> 8) * 4) & 0xff00;
          param_3[0xc] = uVar5;
          uVar5 = uVar5 ^ param_3[5];
          param_3[0xd] = uVar5;
          uVar5 = uVar5 ^ param_3[6];
          param_3[0xe] = uVar5;
          param_3[0xf] = uVar6 ^ uVar5;
          param_3 = param_3 + 8;
        }
      }
    }
  }
  return 0;
}

