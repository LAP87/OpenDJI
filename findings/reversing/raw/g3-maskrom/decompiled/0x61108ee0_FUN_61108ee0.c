/* FUN_61108ee0 @ 0x61108ee0 */

uint FUN_61108ee0(code *param_1,undefined4 param_2,byte *param_3,uint *param_4)

{
  byte bVar1;
  uint uVar2;
  uint uVar3;
  int iVar4;
  uint *puVar5;
  undefined4 *puVar6;
  uint uVar7;
  byte *pbVar8;
  byte *pbVar9;
  uint uVar10;
  uint *puVar11;
  uint uVar12;
  uint uVar13;
  undefined8 uVar14;
  byte local_4c [3];
  byte local_49;
  undefined1 auStack_48 [36];
  
  uVar12 = 0;
  do {
    local_49 = 0;
    pbVar8 = param_3;
    do {
      iVar4 = (int)pbVar8 - (int)param_3;
      pbVar9 = pbVar8 + 1;
      bVar1 = *pbVar8;
      if (bVar1 == 0) break;
      pbVar8 = pbVar9;
    } while (bVar1 != 0x25);
    uVar14 = (*param_1)(param_3,iVar4,param_2);
    iVar4 = (int)((ulonglong)uVar14 >> 0x20);
    uVar7 = (uint)uVar14;
    if ((int)uVar7 < 0) {
      return uVar7;
    }
    uVar12 = uVar12 + uVar7;
    if (bVar1 == 0) {
      return uVar12;
    }
    uVar13 = 0;
    uVar7 = 0;
LAB_61108f26:
    param_3 = pbVar9 + 1;
    bVar1 = *pbVar9;
    uVar10 = (uint)bVar1;
    if (uVar10 == 0) {
      return uVar12;
    }
    if (uVar10 == 99) {
      local_4c[0] = (byte)*param_4;
      uVar7 = (*param_1)(local_4c,1,param_2);
      if ((int)uVar7 < 0) {
        return uVar7;
      }
      puVar11 = param_4 + 1;
      goto LAB_61109346;
    }
    if (uVar10 < 100) {
      if (uVar10 == 0x2e) goto LAB_61108f3c;
      if (uVar10 < 0x2f) {
        if (uVar10 == 0x25) {
          local_4c[0] = bVar1;
          uVar7 = (*param_1)(local_4c,1,param_2);
          if ((int)uVar7 < 0) {
            return uVar7;
          }
          uVar12 = uVar12 + uVar7;
          goto LAB_6110927c;
        }
        if (uVar10 < 0x26) {
          if (uVar10 != 0x20) {
            if (uVar10 == 0x23) {
              uVar7 = uVar7 | 0x80;
              goto LAB_61108f3c;
            }
            goto LAB_6110924c;
          }
          uVar7 = uVar7 | 0x2000;
        }
        else if (uVar10 == 0x2b) {
          uVar7 = uVar7 | 0x200;
        }
        else {
          if (uVar10 != 0x2d) goto LAB_6110924c;
          uVar7 = uVar7 | 0x800;
        }
        goto LAB_61108f3c;
      }
      if (uVar10 == 0x41) {
        uVar7 = uVar7 | 0x100;
LAB_61109230:
        puVar6 = (undefined4 *)((uint)((int)param_4 + 7) & 0xfffffff8);
        puVar11 = puVar6 + 2;
        uVar10 = FUN_61108aa4(auStack_48,iVar4,*puVar6,puVar6[1],uVar7);
        goto LAB_61109248;
      }
      if (uVar10 < 0x42) {
        if (uVar10 - 0x30 < 10) {
          if ((uVar10 == 0x30) && (uVar13 == 0)) {
            uVar7 = uVar7 | 0x1000;
          }
          uVar13 = uVar13 * 10 + (uVar10 - 0x30);
          goto LAB_61108f3c;
        }
        goto LAB_6110924c;
      }
      if (uVar10 == 0x58) {
        uVar7 = uVar7 | 0x100;
        goto LAB_61109146;
      }
      if (uVar10 == 0x61) goto LAB_61109230;
      if (uVar10 == 0x46) {
        uVar7 = uVar7 | 0x100;
        goto LAB_61109212;
      }
LAB_6110924c:
      local_4c[0] = 0x25;
      uVar7 = (*param_1)(local_4c,1,param_2);
      if ((int)uVar7 < 0) {
        return uVar7;
      }
      local_4c[0] = bVar1;
      uVar13 = (*param_1)(local_4c,1,param_2);
      if ((int)uVar13 < 0) {
        return uVar13;
      }
      uVar12 = uVar12 + uVar7 + uVar13;
LAB_6110927c:
      puVar11 = param_4;
    }
    else {
      if (uVar10 == 0x6e) {
        puVar11 = param_4 + 1;
        param_4 = (uint *)*param_4;
        if ((int)(uVar7 << 0x1e) < 0) {
          *param_4 = uVar12;
          param_4[1] = 0;
          goto LAB_611091f6;
        }
        if (-1 < (int)(uVar7 << 0x1f)) {
          if ((int)(uVar7 << 0x1c) < 0) {
            *(char *)param_4 = (char)uVar12;
            goto LAB_611091f6;
          }
          if ((int)(uVar7 << 0x1d) < 0) {
            *(short *)param_4 = (short)uVar12;
            goto LAB_611091f6;
          }
        }
        *param_4 = uVar12;
        goto LAB_611091f6;
      }
      if (0x6e < uVar10) {
        if (uVar10 != 0x74) {
          if (uVar10 < 0x75) {
            if (uVar10 != 0x70) {
              if (uVar10 == 0x73) {
                puVar11 = param_4 + 1;
                uVar7 = uVar7 & 0xffffefff;
                uVar10 = *param_4;
                if (*param_4 == 0) {
                  uVar10 = DAT_61109284;
                }
                goto LAB_61109288;
              }
              goto LAB_6110924c;
            }
            uVar7 = uVar7 | 0x81;
          }
          else if (uVar10 != 0x78) {
            if (uVar10 == 0x7a) {
              uVar7 = uVar7 | 0x10;
              goto LAB_61108f3c;
            }
            if (uVar10 == 0x75) {
              if ((int)(uVar7 << 0x1e) < 0) {
LAB_6110910c:
                puVar5 = (uint *)((uint)((int)param_4 + 7) & 0xfffffff8);
                puVar11 = puVar5 + 2;
                uVar10 = *puVar5;
                uVar2 = puVar5[1];
              }
              else {
                if ((int)(uVar7 << 0x1f) < 0) {
LAB_611090fe:
                  uVar10 = *param_4;
                }
                else if ((int)(uVar7 << 0x1c) < 0) {
                  uVar10 = (uint)(byte)*param_4;
                }
                else {
                  if (-1 < (int)(uVar7 << 0x1d)) {
                    if (-1 < (int)(uVar7 << 0x1b)) {
                      if ((int)(uVar7 << 0x1a) < 0) goto LAB_6110910c;
                      uVar10 = *param_4;
                      uVar2 = 0;
                      puVar11 = param_4 + 1;
                      goto LAB_61109128;
                    }
                    goto LAB_611090fe;
                  }
                  uVar10 = (uint)(ushort)*param_4;
                }
                puVar11 = param_4 + 1;
                uVar2 = 0;
              }
              goto LAB_61109128;
            }
            goto LAB_6110924c;
          }
LAB_61109146:
          if ((int)(uVar7 << 0x1e) < 0) {
LAB_6110917e:
            puVar5 = (uint *)((uint)((int)param_4 + 7) & 0xfffffff8);
            puVar11 = puVar5 + 2;
            uVar10 = *puVar5;
            uVar2 = puVar5[1];
          }
          else {
            if ((int)(uVar7 << 0x1f) < 0) {
LAB_61109170:
              uVar10 = *param_4;
            }
            else if ((int)(uVar7 << 0x1c) < 0) {
              uVar10 = (uint)(byte)*param_4;
            }
            else {
              if (-1 < (int)(uVar7 << 0x1d)) {
                iVar4 = uVar7 << 0x1b;
                if (-1 < iVar4) {
                  if ((int)(uVar7 << 0x1a) < 0) goto LAB_6110917e;
                  uVar10 = *param_4;
                  uVar2 = 0;
                  puVar11 = param_4 + 1;
                  goto LAB_6110919a;
                }
                goto LAB_61109170;
              }
              uVar10 = (uint)(ushort)*param_4;
            }
            puVar11 = param_4 + 1;
            uVar2 = 0;
          }
LAB_6110919a:
          uVar10 = FUN_61108c80(auStack_48,iVar4,uVar10,uVar2,uVar7);
          if ((int)(uVar7 << 0x18) < 0) {
            local_4c[0] = 0x30;
            uVar2 = (*param_1)(local_4c,1,param_2);
            if ((int)uVar2 < 0) {
              return uVar2;
            }
            if ((uVar7 & 0x100) == 0) {
              local_4c[0] = 0x78;
            }
            else {
              local_4c[0] = 0x58;
            }
            uVar3 = (*param_1)(local_4c,1,param_2);
            if ((int)uVar3 < 0) {
              return uVar3;
            }
            uVar12 = uVar12 + uVar2 + uVar3;
          }
          goto LAB_61109288;
        }
        uVar7 = uVar7 | 0x40;
LAB_61108f3c:
        pbVar9 = param_3;
        goto LAB_61108f26;
      }
      if (uVar10 == 0x68) {
        if ((int)(uVar7 << 0x1d) < 0) {
          uVar7 = uVar7 | 8;
        }
        uVar7 = uVar7 | 4;
        goto LAB_61108f3c;
      }
      if (0x68 < uVar10) {
        if (uVar10 != 0x6a) {
          if (uVar10 < 0x6a) goto LAB_6110907a;
          if (uVar10 == 0x6c) {
            if ((int)(uVar7 << 0x1f) < 0) {
              uVar7 = uVar7 | 2;
            }
            uVar7 = uVar7 | 1;
            goto LAB_61108f3c;
          }
          goto LAB_6110924c;
        }
        uVar7 = uVar7 | 0x20;
        goto LAB_61108f3c;
      }
      if (uVar10 != 100) {
        if (uVar10 == 0x66) {
LAB_61109212:
          puVar6 = (undefined4 *)((uint)((int)param_4 + 7) & 0xfffffff8);
          puVar11 = puVar6 + 2;
          uVar10 = FUN_61108cc0(auStack_48,iVar4,*puVar6,puVar6[1],uVar7);
          goto LAB_61109248;
        }
        goto LAB_6110924c;
      }
LAB_6110907a:
      if ((int)(uVar7 << 0x1e) < 0) {
LAB_611090b2:
        puVar5 = (uint *)((uint)((int)param_4 + 7) & 0xfffffff8);
        puVar11 = puVar5 + 2;
        uVar10 = *puVar5;
        uVar2 = puVar5[1];
      }
      else {
        if ((int)(uVar7 << 0x1f) < 0) {
LAB_611090a4:
          uVar10 = *param_4;
        }
        else if ((int)(uVar7 << 0x1c) < 0) {
          uVar10 = (uint)(char)(byte)*param_4;
        }
        else {
          if (-1 < (int)(uVar7 << 0x1d)) {
            if (-1 < (int)(uVar7 << 0x1b)) {
              if ((int)(uVar7 << 0x1a) < 0) goto LAB_611090b2;
              uVar10 = *param_4;
              puVar11 = param_4 + 1;
              uVar2 = (int)uVar10 >> 0x1f;
              goto LAB_611090ce;
            }
            goto LAB_611090a4;
          }
          uVar10 = (uint)(short)(ushort)*param_4;
        }
        puVar11 = param_4 + 1;
        uVar2 = (int)uVar10 >> 0x1f;
      }
LAB_611090ce:
      uVar7 = uVar7 | 0x400;
LAB_61109128:
      uVar10 = FUN_611089be(auStack_48,&local_49,uVar10,uVar2,0x20,uVar7,&local_49);
LAB_61109248:
LAB_61109288:
      uVar2 = FUN_61109622(uVar10);
      if (-1 < (int)(uVar7 << 0x14)) {
        if ((local_49 != 0) && (uVar13 != 0)) {
          uVar13 = uVar13 - 1;
        }
        uVar7 = uVar7 & 0x1000;
        if ((uVar7 != 0) && (local_49 != 0)) {
          local_4c[0] = local_49;
          uVar3 = (*param_1)(local_4c,1,param_2);
          if ((int)uVar3 < 0) {
            return uVar3;
          }
          uVar12 = uVar12 + uVar3;
        }
        for (; uVar2 < uVar13; uVar13 = uVar13 - 1) {
          if (uVar7 == 0) {
            local_4c[0] = 0x20;
          }
          else {
            local_4c[0] = 0x30;
          }
          uVar3 = (*param_1)(local_4c,1,param_2);
          if ((int)uVar3 < 0) {
            return uVar3;
          }
          uVar12 = uVar12 + uVar3;
        }
        if ((uVar7 == 0) && (local_49 != 0)) {
          local_4c[0] = local_49;
          uVar7 = (*param_1)(local_4c,1,param_2);
          if ((int)uVar7 < 0) {
            return uVar7;
          }
          uVar12 = uVar12 + uVar7;
        }
        uVar7 = (*param_1)(uVar10,uVar2,param_2);
        if ((int)uVar7 < 0) {
          return uVar7;
        }
LAB_61109346:
        uVar12 = uVar12 + uVar7;
        goto LAB_611091f6;
      }
      uVar7 = (*param_1)(uVar10,uVar2,param_2);
      if ((int)uVar7 < 0) {
        return uVar7;
      }
      uVar12 = uVar12 + uVar7;
      for (; uVar7 < uVar13; uVar13 = uVar13 - 1) {
        local_4c[0] = 0x20;
        uVar10 = (*param_1)(local_4c,1,param_2);
        if ((int)uVar10 < 0) {
          return uVar10;
        }
        uVar12 = uVar12 + uVar10;
      }
    }
LAB_611091f6:
    param_4 = puVar11;
  } while( true );
}

