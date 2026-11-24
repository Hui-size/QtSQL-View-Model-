# 实验三 · 医院诊疗信息管理系统

双击 `运行诊疗系统.bat`。也可以在 Qt Creator 打开 `ClinicManager.pro`，选择 **Desktop Qt 6.10.3 MinGW 64-bit**，将构建目录设为 `F:/Codex/huancun/ClinicManager/creator-build`，然后运行。

演示账号为 `admin`，密码为 `123456`。数据库为 `data/clinic.sqlite`，内含三条虚构患者记录，可选择 SQLite 连接在 Navicat 中打开。`sql/schema.sql` 是建表脚本，`sql/demo.sql` 是演示数据。年龄根据出生日期实时计算。新增或修改后会清空查询并选中已保存记录，删除后保留当前查询条件。

- `mainwindow.ui` 定义登录、欢迎、列表与编辑页面，`mainwindow.cpp` 处理导航和操作。
- `database.cpp` 封装连接、验证和数据写入，`PatientModel` 把查询结果交给 `QTableView`。
- `tests/clinic_tests.pro` 可用相同的 Qt 套件运行。测试使用临时 SQLite 文件和独立连接核对数据库，下方 PowerShell 命令将测试构建和临时文件放到 F 盘的缓存目录。

```powershell
$env:Path = "F:\QT\qt\6.10.3\mingw_64\bin;F:\QT\qt\Tools\mingw1310_64\bin;$env:Path"
$env:TEMP = 'F:\Codex\huancun\ClinicManager\tests'
$env:TMP = $env:TEMP
New-Item -ItemType Directory -Path $env:TEMP -Force | Out-Null
Push-Location $env:TEMP
try {
    qmake 'F:/QT/QtSql/ClinicManager/tests/clinic_tests.pro' 'CONFIG+=release'
    if ($LASTEXITCODE -ne 0) { throw 'qmake failed' }
    mingw32-make -j4
    if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
    .\release\clinic_tests.exe -o -,txt
} finally {
    Pop-Location
}
```
