/* FUN_61108548 @ 0x61108548 */

void FUN_61108548(undefined4 param_1,int *param_2,uint param_3)

{
  longlong lVar1;
  int iVar2;
  undefined4 uVar3;
  uint uVar4;
  undefined4 uVar5;
  uint uVar6;
  uint uVar7;
  uint uVar8;
  uint uVar9;
  uint uVar10;
  int iVar11;
  uint uVar12;
  int iVar13;
  undefined4 *puVar14;
  uint uVar15;
  undefined4 *puVar16;
  uint uVar17;
  bool bVar18;
  longlong lVar19;
  undefined8 uVar20;
  
  iVar11 = *param_2;
  if (iVar11 == DAT_61108564) {
    uVar3 = FUN_6110bae4();
    FUN_61109434(DAT_611084f8,uVar3);
    lVar19 = FUN_6110bb50(uVar3);
    if (lVar19 == 0) {
      uVar3 = DAT_611084fc;
    }
    else {
      uVar20 = FUN_6110bb34(uVar3);
      uVar6 = (uint)((ulonglong)uVar20 >> 0x20);
      uVar4 = (uint)uVar20;
      if (uVar6 != 0 || (param_3 + 0x1ff & 0xfffffe00) <= uVar4) {
        iVar11 = FUN_61107d08((int)lVar19,(int)((ulonglong)lVar19 >> 0x20),uVar4,uVar6);
        if (iVar11 != 0) {
          uVar3 = DAT_61108504;
          goto LAB_611082f4;
        }
        uVar9 = (uint)((ulonglong)(uint)param_2[3] * (ulonglong)(uint)param_2[4] >> 0x20);
        bVar18 = uVar9 <= uVar6;
        if (uVar6 == uVar9) {
          bVar18 = (uint)((ulonglong)(uint)param_2[3] * (ulonglong)(uint)param_2[4]) <= uVar4;
        }
        if (bVar18) {
          uVar9 = (uint)*(ushort *)(param_2 + 2);
          puVar14 = (undefined4 *)((int)param_2 + uVar9);
          uVar15 = 0;
          if (0x1c < uVar9) {
            puVar14 = (undefined4 *)((int)puVar14 + (uVar9 - 0x1c));
          }
          uVar9 = 0;
          do {
            if ((uint)param_2[5] <= uVar9) {
              FUN_611070e8(1,DAT_6110853c,uVar15,param_2[4]);
              if (uVar15 != param_2[4]) {
                FUN_6110759c(DAT_61108540);
              }
              FUN_611075a8(DAT_61108544);
              return;
            }
            uVar10 = param_2[3];
            uVar7 = (uint)((ulonglong)uVar15 * (ulonglong)uVar10 >> 0x20);
            bVar18 = uVar6 <= uVar7;
            if (uVar7 == uVar6) {
              bVar18 = uVar4 <= (uint)((ulonglong)uVar15 * (ulonglong)uVar10);
            }
            if (bVar18) break;
            uVar17 = (uint)*(ushort *)((int)param_2 + 10);
            uVar7 = puVar14[1];
            puVar16 = puVar14 + 3;
            if (0xc < uVar17) {
              puVar16 = (undefined4 *)((int)puVar16 + (uVar17 - 0xc));
            }
            uVar12 = uVar10 * uVar7;
            if ((uVar10 != 0) && (uVar7 != uVar12 / uVar10)) {
              uVar3 = DAT_61108508;
              goto LAB_611082f4;
            }
            lVar1 = (ulonglong)uVar10 * (ulonglong)uVar15 + (ulonglong)uVar12;
            uVar8 = (uint)((ulonglong)lVar1 >> 0x20);
            bVar18 = uVar8 <= uVar6;
            if (uVar6 == uVar8) {
              bVar18 = (uint)lVar1 <= uVar4;
            }
            if (!bVar18) {
              uVar3 = DAT_6110850c;
              goto LAB_611082f4;
            }
            switch(*(undefined2 *)puVar14) {
            case 0xcac1:
              if (puVar14[2] == uVar17 + uVar12) {
                lVar1 = (ulonglong)uVar10 * (ulonglong)uVar15 + lVar19;
                iVar11 = FUN_61107ca8((int)lVar1,(int)((ulonglong)lVar1 >> 0x20),uVar12,puVar16,0);
                if (iVar11 == 0) {
                  uVar7 = puVar14[1];
                  if (uVar15 <= ~uVar7) goto LAB_611084b6;
                  uVar3 = DAT_61108518;
                }
                else {
                  uVar3 = DAT_61108514;
                }
              }
              else {
                uVar3 = DAT_61108510;
              }
              goto LAB_611082f4;
            case 0xcac2:
              if (puVar14[2] != uVar17 + 4) {
                uVar3 = DAT_6110851c;
                goto LAB_611082f4;
              }
              iVar11 = FUN_6110870c(0x20,uVar10 + 0x1f & 0xffffffe0);
              if (iVar11 == 0) {
                uVar3 = DAT_61108520;
                goto LAB_611082f4;
              }
              uVar7 = param_2[3];
              uVar3 = *puVar16;
              for (uVar10 = 0; uVar10 < uVar7 >> 2; uVar10 = uVar10 + 1) {
                *(undefined4 *)(iVar11 + uVar10 * 4) = uVar3;
              }
              uVar7 = uVar12 / uVar7 + uVar15;
              for (; uVar15 != uVar7; uVar15 = uVar15 + 1) {
                uVar12 = param_2[3];
                lVar1 = (ulonglong)(uVar15 + 1) * (ulonglong)uVar12;
                uVar10 = (uint)lVar1;
                uVar17 = uVar12 * (0xfffffffe < uVar15) + (int)((ulonglong)lVar1 >> 0x20);
                bVar18 = uVar17 <= uVar6;
                if (uVar6 == uVar17) {
                  bVar18 = uVar10 <= uVar4;
                }
                if (!bVar18) {
                  uVar3 = DAT_61108524;
LAB_6110846e:
                  FUN_6110759c(uVar3);
                  thunk_FUN_6110c008(iVar11);
                  return;
                }
                lVar1 = lVar19 + CONCAT44(uVar17 - (uVar10 < uVar12),uVar10 - uVar12);
                iVar2 = FUN_61107ca8((int)lVar1,(int)((ulonglong)lVar1 >> 0x20),uVar12,iVar11,0);
                if (iVar2 != 0) {
                  uVar3 = DAT_61108514;
                  goto LAB_6110846e;
                }
              }
              puVar14 = puVar16 + 1;
              thunk_FUN_6110c008(iVar11);
              break;
            case 0xcac3:
              if (~uVar7 < uVar15) {
                uVar3 = DAT_61108528;
                goto LAB_611082f4;
              }
              uVar15 = uVar15 + uVar7;
              puVar14 = puVar16;
              break;
            case 0xcac4:
              if (puVar14[2] != uVar17) {
                uVar3 = DAT_6110852c;
                goto LAB_611082f4;
              }
              if (~uVar7 < uVar15) {
                uVar3 = DAT_61108530;
                goto LAB_611082f4;
              }
LAB_611084b6:
              uVar15 = uVar15 + uVar7;
              puVar14 = (undefined4 *)((int)puVar16 + uVar12);
              break;
            default:
              FUN_611070e8(0xffffffff,DAT_61108534);
              uVar3 = DAT_61108538;
              goto LAB_611082f4;
            }
            uVar9 = uVar9 + 1;
          } while( true );
        }
      }
      uVar3 = DAT_61108500;
    }
LAB_611082f4:
    FUN_6110759c(uVar3);
    return;
  }
  iVar11 = FUN_6110970c(param_1,DAT_611080d8,param_3,iVar11,param_1,param_2,param_3,iVar11);
  if (iVar11 == 0) {
    return;
  }
  iVar2 = FUN_6110958c(iVar11,DAT_611080dc);
  if (iVar2 == 0) {
    uVar3 = 1;
  }
  else {
    iVar2 = FUN_6110958c(iVar11,DAT_611080e0);
    if (iVar2 != 0) {
      uVar3 = FUN_61109622(DAT_611080e8);
      iVar2 = FUN_61109630(iVar11,DAT_611080e8,uVar3);
      if (iVar2 == 0) {
        iVar2 = ((uint)*(byte *)(iVar11 + 0xf) * 10 + (uint)*(byte *)(iVar11 + 0x10)) * 0x10000000;
        iVar13 = iVar2 >> 0x1f;
        FUN_611070e8(0,DAT_611080ec,iVar11,(uint)*(byte *)(iVar11 + 0x10),iVar2,iVar13,param_3);
        uVar3 = 0;
      }
      else {
        iVar2 = FUN_6110958c(iVar11,DAT_611080f0);
        if (iVar2 == 0) {
          FUN_611070e8(1,DAT_611080f4);
          iVar11 = FUN_6110ba04(param_3,param_2);
          if (iVar11 != 0) {
            uVar3 = DAT_611080f8;
            goto LAB_61108266;
          }
          goto LAB_61107f4e;
        }
        iVar2 = FUN_6110958c(iVar11,DAT_611080fc);
        if (iVar2 == 0) {
          iVar11 = FUN_61102ca8(param_2);
          if (iVar11 == -1) {
            uVar3 = DAT_61108100;
          }
          else {
            if (iVar11 != -2) {
              if (iVar11 != 0) {
                return;
              }
              goto LAB_61107f4e;
            }
            uVar3 = DAT_61108104;
          }
          goto LAB_61108266;
        }
        iVar2 = FUN_6110958c(iVar11,DAT_6110810c);
        if (iVar2 == 0) {
          iVar11 = FUN_611085d8(param_2 + 0x100,param_3);
          if (iVar11 != 0) {
LAB_6110803c:
            uVar3 = DAT_61108108;
LAB_61108232:
            FUN_6110759c(uVar3);
            *DAT_6110829c = 1;
            return;
          }
          uVar3 = 1;
        }
        else {
          iVar2 = FUN_6110958c(iVar11,DAT_61108110);
          if (iVar2 != 0) {
            iVar2 = FUN_6110958c(iVar11,DAT_61108114);
            if (iVar2 == 0) {
              uVar3 = 0x380000;
LAB_61108002:
              iVar11 = FUN_61107cd6(uVar3,0,param_3,param_2,1);
              if (iVar11 != 0) {
                FUN_6110759c(DAT_61108108);
                *DAT_61108128 = 1;
                return;
              }
              goto LAB_61107f4e;
            }
            iVar2 = FUN_6110958c(iVar11,DAT_61108118);
            if (iVar2 == 0) {
              uVar3 = 0x380000;
            }
            else {
              iVar2 = FUN_6110958c(iVar11,DAT_6110811c);
              if (iVar2 == 0) {
                uVar3 = 0x2a000;
                goto LAB_61108002;
              }
              iVar2 = FUN_6110958c(iVar11,DAT_61108120);
              if (iVar2 == 0) {
                uVar3 = 0x2a000;
              }
              else {
                iVar2 = FUN_6110958c(iVar11,DAT_61108124);
                if (iVar2 == 0) {
                  uVar3 = 0xc0000;
                  goto LAB_61108002;
                }
                iVar2 = FUN_6110958c(iVar11,DAT_6110812c);
                if (iVar2 != 0) {
                  iVar2 = FUN_6110958c(iVar11,DAT_61108130);
                  if (iVar2 == 0) {
                    iVar11 = FUN_611035d0(param_2,param_3,0,0);
                    if (iVar11 != 0) {
                      uVar3 = DAT_61108134;
LAB_61108082:
                      FUN_6110759c(uVar3);
                      goto LAB_61107f4e;
                    }
                  }
                  else {
                    iVar2 = FUN_6110958c(iVar11,DAT_61108138);
                    if (iVar2 == 0) {
                      iVar11 = FUN_611035d0(param_2,param_3,0x40000,0);
                      if (iVar11 != 0) {
                        uVar3 = DAT_6110813c;
                        goto LAB_61108082;
                      }
                    }
                    else {
                      iVar2 = FUN_6110958c(iVar11,DAT_61108140);
                      if (iVar2 == 0) {
                        iVar11 = FUN_61102cb0(param_2);
                        if (iVar11 != 0) {
                          FUN_6110759c(DAT_61108144);
                    /* WARNING: Subroutine does not return */
                          FUN_611000e4(0,9);
                        }
                        goto LAB_61107f4e;
                      }
                      iVar2 = FUN_611096c6(iVar11,DAT_61108148);
                      if (iVar2 == 0) {
                        uVar3 = FUN_6110bae4(iVar11);
                        lVar19 = FUN_6110bb50();
                        uVar5 = (undefined4)((ulonglong)lVar19 >> 0x20);
                        if (lVar19 == 0) {
                          uVar3 = DAT_6110828c;
                        }
                        else {
                          uVar20 = FUN_6110bb34(uVar3);
                          iVar11 = (int)((ulonglong)uVar20 >> 0x20);
                          if (iVar11 == 0 && (uint)uVar20 < (param_3 + 0x1ff & 0xfffffe00)) {
                            uVar3 = DAT_61108290;
                            goto LAB_61108266;
                          }
                          if ((*param_2 == DAT_61108294) &&
                             ((uint)(param_2[6] + param_2[4] + param_2[5]) <= param_3)) {
                            iVar2 = FUN_6110c110(param_2);
                            iVar13 = FUN_6110c110(param_2[5] + param_2[4] + (int)param_2,param_2[6])
                            ;
                            if ((iVar13 + iVar2 == 0) &&
                               (iVar2 = FUN_611085d8(param_2,param_3), iVar2 != 0)) {
                              uVar3 = DAT_61108298;
                              goto LAB_61108232;
                            }
                          }
                          iVar11 = FUN_61107d08((int)lVar19,uVar5,(uint)uVar20,iVar11);
                          if (iVar11 == 0) {
                            iVar11 = FUN_61107ca8((int)lVar19,uVar5,param_3,param_2,0);
                            if (iVar11 == 0) goto LAB_61107f4e;
                            uVar3 = DAT_611082a4;
                          }
                          else {
                            uVar3 = DAT_611082a0;
                          }
                        }
LAB_61108266:
                        FUN_6110759c(uVar3);
                        return;
                      }
                      uVar3 = FUN_61107a4c(iVar11);
                      switch(uVar3) {
                      case 10:
                      case 0xb:
                      case 0x11:
                      case 0x12:
                      case 0x14:
                        uVar3 = FUN_61107a4c(iVar11);
                        iVar11 = FUN_6110bc84(param_2,uVar3);
                        break;
                      default:
                        uVar3 = DAT_61108288;
                        goto LAB_611081a0;
                      case 0xd:
                      case 0xf:
                      case 0x15:
                      case 0x16:
                      case 0x17:
                        uVar3 = FUN_61107a4c(iVar11);
                        iVar11 = FUN_6110bc64(param_2,uVar3);
                        break;
                      case 0x10:
                        FUN_61103730(DAT_61108280);
                        FUN_611087a6(DAT_61108284,param_2,0x400);
                        goto LAB_61108058;
                      case 0x13:
                        iVar11 = FUN_6110bdcc(param_2);
                      }
                      if (iVar11 != 0) {
                        uVar3 = DAT_61108278;
LAB_611081a0:
                        FUN_611070e8(0xffffffff,uVar3);
                        return;
                      }
                      FUN_611070e8(1,DAT_6110827c);
                    }
                  }
LAB_61108058:
                  FUN_611075a8(DAT_61108108);
                  goto LAB_61107f4e;
                }
                uVar3 = 0xc0000;
              }
            }
            iVar11 = FUN_61107cd6(uVar3,0,param_3,param_2,2);
            if (iVar11 == 0) goto LAB_61107f4e;
            goto LAB_6110803c;
          }
          iVar11 = FUN_611085d8(param_2 + 0x100,param_3);
          if (iVar11 != 0) goto LAB_6110803c;
          uVar3 = 2;
        }
        iVar2 = 0;
        iVar13 = 0;
      }
      FUN_61107ca8(iVar2,iVar13,param_3,param_2,uVar3);
      goto LAB_61107f4e;
    }
    uVar3 = 2;
  }
  FUN_61107ca8(0,0,param_3,param_2,uVar3);
  FUN_611070e8(0,DAT_611080e4);
LAB_61107f4e:
  FUN_611075a8(DAT_61108108);
  return;
}

