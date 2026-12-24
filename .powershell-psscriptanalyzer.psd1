@{
    ExcludeRules = @(
        # Our own helpers read well without parameter names, such as Add-Fault $path $number $message.
        'PSAvoidUsingPositionalParameters'
        # tools/dev.ps1 and the tests print in colour for a person at a prompt.
        'PSAvoidUsingWriteHost'
        # It asks for -WhatIf on anything named New-, Start-, Stop- or Set-. Ours with those names are helpers inside
        # test scripts, which nobody runs with -WhatIf.
        'PSUseShouldProcessForStateChangingFunctions'
    )
}
