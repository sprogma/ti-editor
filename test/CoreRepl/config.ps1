
Add-Str module.path "$PSScriptRoot/../../../../native/native.dll"
Add-Int net.idle_timeout 60000
Add-Int net.port 1234
Add-Int network.run 1
Add-Flt random.parameter 1.42, 0.83, 0.123
