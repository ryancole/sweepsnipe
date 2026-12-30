# For deploy.ps1 and delete-player.ps1, which run this file in their own scope.

function Invoke-Checked([string] $What, [scriptblock] $Command) {
    & $Command
    if ($LASTEXITCODE -ne 0) {
        throw "$What failed (exit code $LASTEXITCODE)."
    }
}

# Runs SQL as whoever is signed in to az. Batches are separated by GO, as "dotnet ef" writes them. Waits for the database
# to wake up, and calls $OnBlocked with this machine's address if the firewall doesn't let it in.
function Invoke-StatsSql($Azure, [string] $Sql, [scriptblock] $OnBlocked) {
    $Token = Invoke-Checked 'Signing in to the database' { az account get-access-token --resource https://database.windows.net/ --query accessToken --output tsv }
    $Deadline = (Get-Date).AddMinutes(6)
    while ($true) {
        $Connection = [System.Data.SqlClient.SqlConnection]::new("Server=$($Azure.sqlServerAddress.value);Database=$($Azure.databaseName.value);Encrypt=true;Pooling=false;Connect Timeout=30")
        $Connection.AccessToken = $Token
        try {
            $Connection.Open()
            break
        }
        catch {
            $Connection.Dispose()
            $Cause = $_.Exception.GetBaseException()
            if ((Get-Date) -gt $Deadline) { throw }
            if ($Cause.Number -eq 40615 -and $Cause.Message -match "IP address '([0-9.]+)'") {
                & $OnBlocked $Matches[1]
            }
            elseif ($Cause.Number -ne 40613) {
                throw
            }
            Write-Host 'Waiting for the database...'
            Start-Sleep -Seconds 10
        }
    }
    try {
        foreach ($Batch in $Sql -split '(?m)^\s*GO\s*$') {
            if ($Batch.Trim()) {
                $Command = $Connection.CreateCommand()
                $Command.CommandTimeout = 300
                $Command.CommandText = $Batch
                $Command.ExecuteNonQuery() | Out-Null
            }
        }
    }
    finally {
        $Connection.Dispose() # Undoes a migration that failed halfway.
    }
}
