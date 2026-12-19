writeln("\nALLUSERS - Bulk User Editor for Synchronet User Database\n");

(function() {
    var error = false;
    
    /* required values for user matching */     
    var match_rules = [];

    /* items to edit in matched users */
    var edit_rule = {
        flags:{
            1:undefined,
            2:undefined,
            3:undefined,
            4:undefined},
        level:undefined,
        restrictions:undefined,
        exemptions:undefined,
        shell:undefined
    }
    
    /* display command usage */
    function usage() {
        writeln('usage: jsexec allusers.js [[ARS] [...]] [[/modify] [...]]');
        writeln();
        writeln('where ARS is any valid ARS string');
        writeln('    (see http://www.synchro.net/docs/security.html)');
        writeln();
        writeln('where modify is one of:');
        writeln('    L#                     change security level to #');
        writeln('    F#[+|-]<flags>         add or remove flags from flag set #');
        writeln('    E[+|-]<flags>          add or remove exemption flags');
        writeln('    R[+|-]<flags>          add or remove restriction flags');
        writeln('    S<code>                change command shell to <code>');
        writeln();
        writeln('examples: jsexec allusers.js ..');
        writeln();
        writeln('    "L30" /FA              add "A" to flag set #1 for all level 30+ users');
        writeln('    /F3-G                  remove "G" from flag set #3 for all users');
        writeln('    F2B /E-P               remove "P" exemption for all users with FLAG "2B"');
        writeln('    "60$XA" /R+W           add "W" restriction for all level 60+ users');
        writeln('                           with exemption "A"');
        writeln('    "SHELL SIMPLE" /SNOVICE');
        writeln('                           change the command shell of all SIMPLE shell');
        writeln('                           users to NOVICE');
        writeln();
        writeln('NOTE: multi-word ARS strings or ARS strings with special characters');
        writeln('      must be enclosed in "quotes"');
        writeln();
    }

    /* apply argument to edit rule */
    function setEditRule(str) {
        
        str = str.substr(1);
        var level = undefined;
        var flag_set = 1;
        var flags = undefined;
        var exemptions = undefined;
        var restrictions = undefined;
        var shell = undefined;

        switch(str[0].toUpperCase()) {
            case "L":
                level = str.substr(1);
                break;
            case "F":
                if(isNaN(str[1])) {
                    flags = str;
                }
                else {
                    flag_set = str[1];
                    flags = str.substr(2);
                }
                break;
            case "E":
                exemptions = str.substr(1);
                break;
            case "R":
                restrictions = str.substr(1);
                break;
            case "S":
                shell = shellCode(str.substr(1));
                if(!shell) {
                    writeln("* Invalid command shell: " + str.substr(1));
                    error = true;
                }
                break;
            default:
                writeln("* Invalid edit rule: " + str);
                error = true;
                break;
        }
        
        if(level && level < 1 || level > 99) {
            writeln("* Invalid security level: " + level);
            error = true;
        }
        if(flag_set < 1 || flag_set > 4) {
            writeln("* Invalid flag set: " + flag_set);
            error = true;
        }
            
        if(level && !edit_rule.level)
            edit_rule.level = level;
        if(flags && !edit_rule.flags[flag_set])
            edit_rule.flags[flag_set] = parseFlags(flags);
        if(restrictions && !edit_rule.restrictions)
            edit_rule.restrictions = parseFlags(restrictions);
        if(exemptions && !edit_rule.exemptions)
            edit_rule.exemptions = parseFlags(exemptions);
        if(shell && !edit_rule.shell)
            edit_rule.shell = shell;
    }

    /* return the configured command shell code matching str (any case) */
    function shellCode(str) {
        var f = new File(system.ctrl_dir + "main.ini");
        if(!str || !f.open("r"))
            return undefined;
        var sections = f.iniGetSections("shell:") || [];
        f.close();
        for(var i = 0; i < sections.length; i++) {
            var code = sections[i].substr(6);
            if(code.toUpperCase() == str.toUpperCase())
                return code;
        }
        return undefined;
    }

    /* parse a +/- flag string and return a flag set/unset object */
    function parseFlags(str) {
        var flags = {
            set:undefined,
            unset:undefined
        };
        var set = true;
        
        str = str.split("");
        for(var _f in str) {
        	var f = str[_f];
            if(f == "+")
                set = true;
            else if(f == "-")
                set = false;
            else if(flags_str(f) > 0) {
                if(set) 
                    flags.set |= flags_str(f);
                else
                    flags.unset |= flags_str(f);
            }
            else {
                writeln("* Invalid flag: " + f);
            }
        }
        
        return flags;
    }

    /* return a list of users that fit the match rule */
    function matchUsers() {
        var matches = [];
        var lastuser = system.lastuser;
        user_loop:
        for(var u = 1; u <= lastuser; u++) {
            var usr = new User(u);
            for(var _m in match_rules) {
            	var m = match_rules[_m];
                if(!usr.compare_ars(m))
                    continue user_loop;
            }
            matches.push(usr);
        }
        return matches;
    }

    /* edit them bitches */
    function editUsers(matches, rule) {
        for(var _m in matches) {
        	var m = matches[_m];
            if(rule.level) 
                m.security.level = Number(rule.level);
                
            flag_loop:
            for(var s in rule.flags) {
                if(!rule.flags[s])
                    continue flag_loop;
                m.security["flags" + s] |= rule.flags[s].set;
                m.security["flags" + s] &= ~rule.flags[s].unset;
            }
            
            if(rule.exemptions) {
                m.security.exemptions |= rule.exemptions.set;
                m.security.exemptions &= ~rule.exemptions.unset;
            }

            if(rule.restrictions) {
                m.security.restrictions |= rule.restrictions.set;
                m.security.restrictions &= ~rule.restrictions.unset;
            }

            if(rule.shell)
                m.command_shell = rule.shell;
            
            writeln("Modified user record #" + m.number);
        }
        writeln("Modified " + matches.length + " record(s)");
    }

    /* if no arguments were passed, display command usage */
    if(argc == 0) {
        usage();
        return;
    }
    
    /* parse command arguments */
    while(argv.length > 0) {
        var arg = argv.shift();
        if(arg[0] == "/") 
            setEditRule(arg);
        else
            match_rules.push(arg);
    }
    
    /* if there was an error processing the request, exit */
    if(error) {
        writeln("\nError(s) processing request");
        return false;
    }

    /* search user list and return matches */
    var matches = matchUsers();
    
    /* edit matched users */
    editUsers(matches, edit_rule);
        
    return true;
})();

writeln();


