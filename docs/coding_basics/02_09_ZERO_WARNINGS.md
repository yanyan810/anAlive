# 02_09 警告ゼロ

## 学校の要求と改修前の判定

/W3 以上と /WX を設定し、ソリューションをリビルドしてコンパイラ・リンカ警告を 0 件にする。**改修前は一部対応済み。** 本体の三構成には /W3、コンパイラ /WX、リンカ /WX があった。DebugAIViewer には /WX がなく、別途ビルドする EnemyAIDiagnostics のリンカにも /WX がなかった。本体には既存の `/ignore:4049` が指定されていた。

## 改修とコード例

```xml
<!-- DebugAIViewer に追加した設定 -->
<TreatWarningAsError>true</TreatWarningAsError>
<TreatLinkerWarningAsErrors>true</TreatLinkerWarningAsErrors>
```

- [CG2_Setup.vcxproj](../../CG2_Setup.vcxproj#L130) 130・139・147 行以降。本体の /W3 とコンパイラ・リンカ /WX を三構成で確認した。/ignore:4049 を削除し、Development のデバッグ情報を /Z7 にした。
- [DebugAIViewer.vcxproj](../../Engine/DebugAI/Tools/DebugAIViewer/DebugAIViewer.vcxproj#L32) 32〜33 行と [EnemyAIDiagnostics.vcxproj](../../Game/LiveDevelopment/EnemyAIDiagnostics.vcxproj#L44) 44 行。自作の追加プロジェクトへ警告エラー化を適用した。
- [HotelEscape.h](../../Game/HotelEscape.h#L239) 239 行以降。/W4 /WX で動く既存の独立テストで検出したメンバ変数の隠蔽 C4458 を、局所名 `kickDuration` で解消した。

## 根拠、検証、例外

[構成別の警告数とログ](00_SUMMARY.md)。第三者ビルドのデバッグ情報生成に発生した C1902 は警告とは別の環境エラーであり、回避設定を総括に記録する。DirectXTex のプロジェクト設定はベンダーの管理範囲。IntelliSense のみの警告は集計対象外。参照教材 CG2「00_02_資料_警告を放置しないようにしよう」はリンクと Drive の検索で本文を確認できなかった。SR1 02_09 の本文と依頼の判定基準を適用した。

### この環境での再実行

追加の PDB 設定は記録した環境でのみ使用する。リポジトリ直下から検証用 PowerShell を実行すると、`/t:Rebuild` と x64、UTF-8 のファイルログが選ばれる。

```powershell
pwsh -NoProfile -File generated/tmp/sr1-build.ps1 -Configuration Debug -Target Rebuild -Stage rerun
```

同じコマンドの構成引数で Release、Development も選べる。[ローカル MSBuild インポート](../../generated/tmp/sr1-local-pdb.targets)

別の作業環境で同じ C1902 が出る場合は、次の内容をローカルの `.targets` に保存し、MSBuild の `/p:ForceImportAfterCppTargets=<絶対パス>` で指定する。

```xml
<Project>
  <ItemGroup Condition="'$(MSBuildProjectName)' == 'DirectXTex_Desktop_2022_Win10' Or '$(MSBuildProjectName)' == 'DebugAIViewer'">
    <ClCompile Update="@(ClCompile)">
      <DebugInformationFormat>OldStyle</DebugInformationFormat>
      <SupportJustMyCode>false</SupportJustMyCode>
    </ClCompile>
  </ItemGroup>
</Project>
```

## 最終判定と提出時の説明

**対応済み。** Debug、Release、Development の x64 リビルドはすべてコンパイラ 0 件、リンカ 0 件。「本体・補助ツールの警告をエラーにし、Debug、Release、Development はソリューションをリビルドした結果を提出資料に添付しました。」

[学校資料 02_09](https://docs.google.com/presentation/d/1IaDCMAJZ9wjxkilOzM9tbs-oGAxc6SzbLy5X_2Bo9Z4/edit)

