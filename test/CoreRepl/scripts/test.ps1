using namespace CoreApiWrapper

function New-Operation {
    param(
        [ulong]$Type,
        $Argument
    )

    [OperationHandle]::Create($Type, $Argument)
}

function Test-Core {
    Write-Host "InitSystems result: $initRes"

    $self = [CoreNetwork]::GetSelfNode()
    $nodes = [CoreNetwork]::ListNodes()
    Write-Host "Self node: $self | Active nodes: $($nodes -join ', ')"
    [CoreNetwork]::GetNodeStat($self)

    # $opArgs = [UniversalBuilder]::new().AddI64(42).AddF64(3.14)
    $opArgs = [UniversalBuilder]::new()
    $op = [OperationHandle]::Create(0xAB0BA, $opArgs)
    $opArgs.Dispose()

    Write-Host "Created Operation ID: $($op.Id)"
    $deps = $op.GetDeps()
    $serializedOp = $op.Serialize()
    Write-Host "Deps count: $($deps.Count) | Serialized bytes: $($serializedOp.Length)"

    $reqArgs = [UniversalBuilder]::new().
        AddU64($op.Id).
        AddI64(1).
        AddI64(0).
        AddI64(2).
        AddI64(0)

    $req = [RequestItem]::new(0xBAD, $reqArgs)
    $tasks = [CoreNetwork]::Run($self, @($req))
    $task = $tasks[0]

    $ptr = [UniversalPtr]::new()
    while (-not $task.TryGetResult([ref]$ptr)) {
        Write-Host "running..."
        Start-Sleep -Milliseconds 10
    }

    if (-not $ptr.IsNull) {
        $resCount = $ptr.GetI64(0)
        $resArr = $ptr.PtrFromOffset(8)
        Write-Host "result: $resCount segments from $resArr"    
        for ($i = 0; $i -lt $resCount; ++$i) {
            $itemOpId = $resArr.GetU64(24 * $i)
            $itemData = $resArr.GetPtr(24 * $i + 8)
            $itemSize = $resArr.GetU64(24 * $i + 16)
            Write-Host "${i}: reading $itemSize bytes from $itemData for op_id=$itemOpId"
            $bytes = $itemData.GetBytes(0, $itemSize)
            $enc = [System.Text.Encoding]::GetEncoding(1251)
            $text = $enc.GetString($bytes)
            Write-Host "seg[$i] = $text from op=$itemOpId"
        }
    }

    $task.Dispose()
    [CoreNetwork]::Quit()
}
