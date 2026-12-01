"""Extract MSVC decorated declarations with Clang; optionally emit import slots.

Example (run in a VS x64 Developer Command Prompt):
  python generate_msvc_bindings.py Anno5Extender/CBehaviourAutoBuild.h \
    --ast-filter A5Ext --match CBehaviourAutoBuild --json names.json \
    --bindings bindings.cpp -- -IAnno5Extender

Only dllimport functions are selected by default. --all-functions includes other
linkable function declarations. using/typedef are resolved by Clang, not regex.
Class-format import slots start Unbound; initialize them before imported calls.
ValueSmuggler<DllEntry> addresses resolve during static initialization through
AddressTemplate::Get(), independently of explicit import-slot initialization.
No native RVAs, executable identity checks or game object layouts are inferred.

The nearest .vcxproj is evaluated automatically (Release|x64); --project selects
one explicitly and --no-msbuild keeps manual flags only. Evaluation runs no build
targets or package installation. Use --compile-item FILE.cpp when a header has
several compilation contexts. Imported props, vcpkg, include paths, definitions
and forced includes are taken from the evaluated compilation item. --solution-dir
and repeatable --msbuild-property NAME=VALUE supply solution-specific properties.
Extra joined Clang flags after -- override evaluated options; /I, /D, /U and /FI
are also accepted there. Unsupported AdditionalOptions are recorded in the JSON.
"""
import argparse
import hashlib
import json
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
from urllib.parse import unquote

FUNCTIONS = {'FunctionDecl', 'CXXMethodDecl', 'CXXConstructorDecl',
             'CXXDestructorDecl', 'CXXConversionDecl'}
CONTEXTS = {'NamespaceDecl', 'CXXRecordDecl', 'RecordDecl',
            'ClassTemplateSpecializationDecl', 'ClassTemplatePartialSpecializationDecl'}
HEADERS = {'.h', '.hpp', '.hxx', '.hh', '.inc', '.inl'}


def windows_arguments(text):
    """Split MSVC additional options using Windows quote/backslash rules."""
    result, token, quoted, started = [], '', False, False
    index = 0
    while index < len(text):
        char = text[index]
        if char.isspace() and not quoted:
            if started:
                result.append(token); token, started = '', False
            index += 1
            continue
        started = True
        if char == '\\':
            end = index
            while end < len(text) and text[end] == '\\':
                end += 1
            count = end - index
            if end < len(text) and text[end] == '"':
                token += '\\' * (count // 2)
                if count % 2:
                    token += '"'
                else:
                    if quoted and end + 1 < len(text) and text[end + 1] == '"':
                        token += '"'
                        end += 1
                    else:
                        quoted = not quoted
                index = end + 1
            else:
                token += '\\' * count; index = end
        elif char == '"':
            if quoted and index + 1 < len(text) and text[index + 1] == '"':
                token += '"'; index += 2
            else:
                quoted = not quoted; index += 1
        else:
            token += char; index += 1
    if quoted:
        raise ValueError('Unterminated quote in MSBuild AdditionalOptions')
    if started:
        result.append(token)
    return result


def msbuild_list(text):
    items, current, quoted = [], '', False
    for char in text or '':
        if char == '"':
            quoted = not quoted
        if char == ';' and not quoted:
            if current.strip(): items.append(unquote(current.strip()))
            current = ''
        else:
            current += char
    if quoted:
        raise ValueError('Unterminated quote in MSBuild list')
    if current.strip(): items.append(unquote(current.strip()))
    return items


def setting_path(value, directory):
    value = value.strip()
    if len(value) >= 2 and value[0] == value[-1] == '"':
        value = value[1:-1]
    if '$(' in value or '%(' in value or '*Undefined*' in value:
        raise ValueError('Unresolved MSBuild path: ' + value + '; supply --solution-dir or --msbuild-property as needed')
    path = Path(value)
    return str(path if path.is_absolute() else (directory / path).resolve())


def msvc_preprocessing_options(options, directory):
    """Translate parsing settings, never MSVC build/output actions."""
    result, ignored = [], []
    index = 0
    while index < len(options):
        token = options[index]
        prefix = next((p for p in ('/external:I', '/FI', '/I', '/D', '/U') if token.startswith(p)), None)
        if prefix:
            value = token[len(prefix):]
            if not value:
                index += 1
                if index == len(options): raise ValueError('Missing argument for ' + prefix)
                value = options[index]
            if prefix in ('/I', '/external:I', '/FI'):
                value = setting_path(value, directory)
            flag = {'/I': '-I', '/external:I': '-isystem', '/FI': '-include', '/D': '-D', '/U': '-U'}[prefix]
            result += [flag, value]
        elif token in ('/GR-', '/GR'):
            result.append('-fno-rtti' if token == '/GR-' else '-frtti')
        elif token == '/X':
            result += ['-nostdinc', '-nostdinc++']
        elif token.startswith('/std:'):
            standard = token[5:]
            result.append('-std=' + ('c++2c' if standard == 'c++latest' else standard))
        else:
            ignored.append(token)
        index += 1
    return result, ignored


def nearest_project(source):
    for directory in (source.parent, *source.parents):
        projects = sorted(directory.glob('*.vcxproj'))
        if len(projects) > 1:
            raise ValueError('Multiple nearby VC++ projects; select one with --project')
        if projects:
            return projects[0]
    return None


def find_msbuild(explicit=None):
    if explicit:
        found = shutil.which(explicit)
        if found: return found
        raise ValueError('MSBuild executable not found: ' + explicit)
    found = shutil.which('MSBuild.exe') or os.environ.get('MSBUILD_EXE_PATH')
    if found and Path(found).is_file(): return found
    install = Path(os.environ.get('ProgramFiles(x86)', 'C:/Program Files (x86)')) / 'Microsoft Visual Studio/Installer/vswhere.exe'
    if install.is_file():
        result = subprocess.run([str(install), '-latest', '-products', '*', '-requires', 'Microsoft.Component.MSBuild',
                                 '-find', r'MSBuild\Current\Bin\MSBuild.exe'], capture_output=True, text=True, timeout=30)
        for line in result.stdout.splitlines():
            if Path(line.strip()).is_file(): return line.strip()
    raise ValueError('MSBuild 17.8+ required for project evaluation; use --msbuild PATH or --no-msbuild with explicit flags')


MSBUILD_FIELDS = ('AdditionalIncludeDirectories', 'ExternalIncludeDirectories', 'PreprocessorDefinitions',
                  'UndefinePreprocessorDefinitions', 'ForcedIncludeFiles', 'AdditionalOptions',
                  'LanguageStandard', 'IgnoreStandardIncludePath', 'RuntimeLibrary', 'RuntimeTypeInfo', 'ExceptionHandling')


def project_context(project, source, configuration, platform, executable=None, compile_item=None, properties=(), solution_dir=None, ignore_standard=False):
    project = project.resolve(strict=True)
    if project.suffix.lower() != '.vcxproj': raise ValueError('--project requires a .vcxproj file')
    globals_ = {'Configuration': configuration, 'Platform': platform}
    if solution_dir: globals_['SolutionDir'] = str(solution_dir.resolve()) + os.sep
    for item in properties:
        key, separator, value = item.partition('=')
        if not separator or not re.fullmatch(r'[A-Za-z_]\w*', key) or key.lower() in ('configuration', 'platform'):
            raise ValueError('Use --msbuild-property NAME=VALUE; select Configuration/Platform using their dedicated options')
        globals_[key] = value
    command = [find_msbuild(executable), str(project), '-nologo', '-verbosity:quiet']
    for key, value in globals_.items():
        escaped = value.replace('%', '%25').replace(';', '%3B')
        command.append('-p:' + key + '=' + escaped)
    command += ['-getProperty:MSBuildProjectDirectory,IncludePath,ExternalIncludePath,SolutionDir,VcpkgTriplet,VCToolsVersion,WindowsTargetPlatformVersion',
                '-getItem:ClCompile']
    completed = subprocess.run(command, cwd=project.parent, capture_output=True, encoding='utf-8-sig', errors='strict', timeout=120)
    if completed.returncode:
        raise ValueError('MSBuild evaluation failed (no build requested):\n' + completed.stdout + completed.stderr)
    try:
        evaluated = json.loads(completed.stdout)
        props, items = evaluated['Properties'], evaluated.get('Items', {}).get('ClCompile', [])
    except (ValueError, KeyError) as error:
        raise ValueError('MSBuild did not return evaluation JSON; MSBuild 17.8+ is required:\n' + completed.stdout[:4000]) from error
    items = [item for item in items if str(item.get('ExcludedFromBuild', '')).lower() != 'true']
    if not items: raise ValueError('No active ClCompile items for this configuration; use --no-msbuild with explicit parsing flags')
    wanted = Path(compile_item) if compile_item else source
    if compile_item and not wanted.is_absolute(): wanted = project.parent / wanted
    selected = [item for item in items if Path(item['FullPath']).resolve() == wanted.resolve()]
    if compile_item and not selected: raise ValueError('--compile-item is not an active ClCompile item: ' + str(wanted))
    if not selected:
        contexts = {tuple(str(item.get(key, '')) for key in MSBUILD_FIELDS) for item in items}
        if len(contexts) != 1:
            raise ValueError('Header has multiple MSBuild compilation contexts; select its source with --compile-item FILE.cpp')
        selected = items[:1]
    item = selected[0]
    directory = Path(props['MSBuildProjectDirectory'])
    options = windows_arguments(item.get('AdditionalOptions', ''))
    ignore_standard = ignore_standard or '/X' in options or str(item.get('IgnoreStandardIncludePath', '')).lower() == 'true'
    flags = []
    for key, flag in (('AdditionalIncludeDirectories', '-I'), ('ExternalIncludeDirectories', '-isystem')):
        for value in msbuild_list(item.get(key, '')): flags += [flag, setting_path(value, directory)]
    for value in msbuild_list(props.get('ExternalIncludePath', '')): flags += ['-isystem', setting_path(value, directory)]
    if not ignore_standard:
        for value in msbuild_list(props.get('IncludePath', '')): flags += ['-isystem', setting_path(value, directory)]
    else:
        flags += ['-nostdinc', '-nostdinc++']
    runtime = str(item.get('RuntimeLibrary', ''))
    if runtime:
        flags += ['-D_MT']
        if runtime.endswith('DLL'): flags += ['-D_DLL']
        if 'Debug' in runtime: flags += ['-D_DEBUG']
    for key, flag in (('PreprocessorDefinitions', '-D'), ('UndefinePreprocessorDefinitions', '-U')):
        for value in msbuild_list(item.get(key, '')): flags += [flag, value]
    for value in msbuild_list(item.get('ForcedIncludeFiles', '')): flags += ['-include', setting_path(value, directory)]
    if str(item.get('RuntimeTypeInfo', '')).lower() == 'false': flags += ['-fno-rtti']
    extra, ignored = msvc_preprocessing_options(options, directory)
    flags += extra
    standard = {'stdcpp14': 'c++14', 'stdcpp17': 'c++17', 'stdcpp20': 'c++20',
                'stdcpp23': 'c++23', 'stdcpplatest': 'c++2c'}.get(item.get('LanguageStandard'), 'c++14')
    report = dict(project=str(project), configuration=configuration, platform=platform,
                  compile_item=item['FullPath'], command=command, properties=props,
                  compiler_metadata={key: item.get(key, '') for key in MSBUILD_FIELDS},
                  clang_arguments=flags, ignored_additional_options=ignored,
                  limitations=['Parsing context only; not a full MSVC compiler-command reproduction.',
                               'PCH files are not consumed; missing generated headers require a separate project build.'],
                  scope='MSBuild evaluation only; no targets, compilation, restore or vcpkg installation requested')
    return flags, standard, report


def documents(text):
    """Clang's AST name filter can produce several concatenated JSON roots."""
    decoder = json.JSONDecoder()
    position = 0
    while position < len(text):
        while position < len(text) and text[position].isspace():
            position += 1
        if position == len(text):
            break
        root, position = decoder.raw_decode(text, position)
        yield root


def extract(roots, matches, all_functions, source=None):
    contexts, candidates, class_files, type_names, aliases = {}, [], {}, set(), {}
    using_members = set()
    last_file = source
    file_contents = {}

    def declaration_file(node, inherited):
        # Clang omits repeated file fields. Validate the class identifier at its
        # byte offset before trusting an inherited/elided source location.
        nonlocal last_file
        loc = node.get('loc', {})
        loc = loc.get('expansionLoc', loc.get('spellingLoc', loc))
        if loc.get('file'):
            last_file = Path(loc['file']).resolve()
        for candidate in (last_file, inherited, source):
            if candidate is None or 'offset' not in loc:
                continue
            candidate = Path(candidate)
            if not candidate.is_file():
                continue
            name = node.get('name', '').encode('utf-8')
            offset = loc['offset']
            if candidate not in file_contents:
                file_contents[candidate] = candidate.read_bytes()
            if name and file_contents[candidate][offset:offset + len(name)] == name:
                return candidate.resolve()
        return None

    def visit(node, context=(), imported_class=False, owner=None, file_hint=None, access=None):
        if node.get('isImplicit'):
            return
        kind, name = node.get('kind'), node.get('name', '')
        children = node.get('inner', [])
        if kind == 'UsingDecl' and name:
            using_members.add((context, name.rsplit('::', 1)[-1]))
        located = declaration_file(node, file_hint)
        file_hint = located or file_hint
        own_import = any(c.get('kind') == 'DLLImportAttr' for c in children)
        if name and kind in CONTEXTS | {'TypeAliasDecl', 'TypedefDecl', 'EnumDecl'} and kind != 'NamespaceDecl':
            full = '::'.join(context + (name,))
            type_names.add(full)
            if kind in {'TypeAliasDecl', 'TypedefDecl'}:
                aliases[full] = (context, node.get('type', {}).get('desugaredQualType', node.get('type', {}).get('qualType', '')))
        if kind in CONTEXTS:
            context = context + ((name,) if name else ())
            if node.get('id'):
                contexts[node['id']] = context
            imported_class = own_import if kind != 'NamespaceDecl' else False
            if kind != 'NamespaceDecl':
                owner = '::'.join(context)
                if located and (node.get('completeDefinition') or owner not in class_files):
                    class_files[owner] = located
        if kind in FUNCTIONS and node.get('mangledName'):
            candidates.append((node, context, own_import or imported_class, owner, access))
        child_access = ('private' if node.get('tagUsed') == 'class' else 'public') if kind in CONTEXTS and kind != 'NamespaceDecl' else access
        for child in children:
            if child.get('kind') == 'AccessSpecDecl':
                child_access = child.get('access', child_access)
            visit(child, context, imported_class, owner, file_hint, child_access)

    for root in roots:
        visit(root)
    result = {}
    overloads = {}
    for node, context, _, owner, _ in candidates:
        scope = contexts.get(node.get('parentDeclContextId'), context)
        overloads.setdefault((scope, node['name']), set()).add(node['mangledName'])
    def qualify_type(text, context, seen=()):
        def replace(match):
            token = match.group()
            for length in range(len(context), -1, -1):
                candidate = '::'.join(context[:length] + (token,))
                if candidate in type_names:
                    if candidate in aliases and candidate not in seen:
                        scope, target = aliases[candidate]
                        return qualify_type(target, scope, seen + (candidate,))
                    return '::' + candidate
            return token
        return re.sub(r'(?<![\w:])(?:[A-Za-z_]\w*::)*[A-Za-z_]\w*', replace, text)

    for node, context, imported, owner, access in candidates:
        context = contexts.get(node.get('parentDeclContextId'), context)
        if '::'.join(context) in class_files:
            owner = '::'.join(context)
        qualified = '::'.join(context + (node['name'],))
        if not all_functions and not imported:
            continue
        if matches and not any(match in qualified for match in matches):
            continue
        symbol = node['mangledName']
        # This generator targets function import POINTER symbols on MSVC x64.
        slot = 'AnnoGeneratedImport_' + hashlib.sha256(symbol.encode()).hexdigest()[:20]
        result[symbol] = dict(qualified_name=qualified, kind=node['kind'],
                              owner_class=owner, method_name=node['name'],
                              declaration_file=str(class_files[owner]) if owner in class_files else None,
                              signature=node.get('type', {}).get('qualType', ''),
                              key_signature=qualify_type(node.get('type', {}).get('qualType', ''), context),
                              member_access=access, static_method=node.get('storageClass') == 'static',
                              overloaded=len(overloads[(context, node['name'])]) > 1 or (context, node['name']) in using_members,
                              dllimport=imported, mangled_name=symbol,
                              import_symbol='__imp_' + symbol, slot=slot)
    return sorted(result.values(), key=lambda r: (r['qualified_name'], r['mangled_name']))


def initializer_declaration(header_bytes, names):
    """Append missing namespace-scope declarations, preserving BOM and newlines."""
    text = header_bytes.decode('utf-8-sig')
    newline = '\r\n' if '\r\n' in text else '\n'
    # Existing generated blocks and ordinary declarations in this namespace are
    # recognized. Comments cannot masquerade as a declaration.
    clean = re.sub(r'/\*.*?\*/|//[^\r\n]*|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', '', text, flags=re.S)
    outer = re.match(r'\s*(?:/\*.*?\*/\s*|//[^\n]*\n\s*)*#\s*ifndef\s+(\w+)\s*\n\s*#\s*define\s+\1\b', text, re.S)
    guard_name = outer[1] if outer else None
    conditional, visibility, pieces = [], bytearray(), []
    for line in clean.splitlines(keepends=True):
        directive = re.match(r'^\s*#\s*(\w+)\b(.*)', line)
        if directive:
            tag, argument = directive[1], directive[2].strip()
            if tag in ('if', 'ifdef', 'ifndef'):
                conditional.append(not conditional and tag == 'ifndef' and argument == guard_name)
            elif tag in ('else', 'elif') and conditional:
                conditional[-1] = False
            elif tag == 'endif' and conditional:
                conditional.pop()
        visibility.extend([int(all(conditional))] * len(line))
        pieces.append(re.sub(r'[^\r\n]', ' ', line) if directive else line)
    clean = ''.join(pieces)
    # A same-spelled nested namespace is NOT the global A5Ext::AddressLibrary.
    tokens = re.compile(r'\bnamespace\s+([A-Za-z_]\w*(?:\s*::\s*[A-Za-z_]\w*)*)\s*\{|[{}]|\bvoid\s+([A-Za-z_]\w*)\s*\(\s*\)\s*;')
    stack, declared = [], set()
    for token in tokens.finditer(clean):
        if token.group(1):
            stack.append(re.split(r'\s*::\s*', token.group(1)))
        elif token.group() == '{':
            stack.append(None)
        elif token.group() == '}':
            if stack:
                stack.pop()
        elif visibility[token.start()] and all(scope is not None for scope in stack) and [part for scope in stack for part in scope] == ['A5Ext', 'AddressLibrary']:
            declared.add(token.group(2))
    missing = sorted(set(names) - declared)
    if not missing:
        return header_bytes, []
    block = (newline + '// Binding initializers generated by generate_msvc_bindings.py.' + newline +
             'namespace A5Ext::AddressLibrary {' + newline +
             ''.join('    void ' + name + '();' + newline for name in missing) + '}' + newline)
    # Keep a conventional outer include guard effective for the new declarations.
    guard = re.match(r'\s*(?:/\*.*?\*/\s*|//[^\n]*\n\s*)*#\s*ifndef\s+(\w+)\s*\n\s*#\s*define\s+\1\b', text, re.S)
    ending = re.search(r'^[ \t]*#\s*endif\b[^\r\n]*(?:\r?\n)?\s*\Z', text, re.M)
    if guard and ending:
        text = text[:ending.start()] + block + text[ending.start():]
    else:
        text = text.rstrip('\r\n') + newline + block
    encoded = text.encode('utf-8')
    if header_bytes.startswith(b'\xef\xbb\xbf'):
        encoded = b'\xef\xbb\xbf' + encoded
    return encoded, missing


def header_include(path, output_base):
    try:
        return Path(os.path.relpath(path, output_base.resolve())).as_posix()
    except ValueError:
        return path.as_posix()


def smuggler_key(row, overloaded):
    if row['kind'] in {'CXXConstructorDecl', 'CXXDestructorDecl'}:
        return None, 'Constructors/destructors cannot be member-pointer template keys.'
    if row.get('member_access') not in (None, 'public'):
        return None, 'Non-public member keys require an explicit access/friend declaration.'
    reference = '&::' + row['owner_class'] + '::' + row['method_name']
    if not overloaded:
        return reference, None
    signature = row.get('key_signature', row['signature'])
    match = re.fullmatch(r'(.+?)\s*\((.*)\)(.*)', signature)
    if not match or match[2].lstrip().startswith(('*', '&')) or not re.fullmatch(
            r'(?:\s*(?:const|volatile|&&|&|noexcept(?:\([^)]*\))?))*\s*', match[3]):
        return None, 'Overload signature needs a manually verified member-pointer key: ' + signature
    pointer = '*' if row.get('static_method') else '::' + row['owner_class'] + '::*'
    return 'static_cast<' + match[1].rstrip() + ' (' + pointer + ')(' + match[2] + ')' + match[3] + '>(' + reference + ')', None


def class_bindings(rows, header, rvas, template=False):
    groups = {}
    for row in rows:
        owner = row['owner_class']
        if not owner:
            raise ValueError('Class format requires class members; use --format raw for free functions')
        groups.setdefault(owner, []).append(row)
    short_counts = {}
    for owner in groups:
        short = owner.split('::')[-1]
        if not re.fullmatch(r'[A-Za-z_]\w*', short, flags=re.ASCII):
            raise ValueError('Template/special class names require a verified concrete owner declaration')
        short_counts[short] = short_counts.get(short, 0) + 1
    outputs = {}
    for owner, methods in sorted(groups.items()):
        short = owner.split('::')[-1]
        stem = short if short_counts[short] == 1 else short + '_' + hashlib.sha256(owner.encode()).hexdigest()[:8]
        names = {}
        for row in methods:
            row['binding_initializer'] = 'Initialize_' + stem + 'Bindings'
            method = row['method_name']
            method = re.sub(r'\W', '_', method[:1].lower() + method[1:])
            row['slot'] = stem + '_' + method
            names[row['slot']] = names.get(row['slot'], 0) + 1
        for row in methods:
            if names[row['slot']] > 1:
                row['slot'] += '_' + hashlib.sha256(row['mangled_name'].encode()).hexdigest()[:8]
        method_counts = {}
        for row in methods:
            method_counts[row['method_name']] = method_counts.get(row['method_name'], 0) + 1
        for row in methods:
            key, reason = smuggler_key(row, row.get('overloaded', method_counts[row['method_name']] > 1))
            row['smuggler_key'], row['smuggler_omission'] = key, reason
            row['address_instance'] = row['slot'] + '_address'
        include = header[owner] if isinstance(header, dict) else header
        lines = ['#include <intrin.h>', '#include ' + json.dumps(include), '#include <cstdint>', '#include "Log.h"','',
                 '// Generated bindings: validate executable/signatures before initializing.',
                 '// Compile once; do not provide competing import-library symbols.']
        for row in methods:
            option = '/alternatename:' + row['import_symbol'] + '=' + row['slot']
            lines.append('#pragma comment(linker, ' + json.dumps(option) + ')')
        lines += ['', 'extern "C" {']
        for row in methods:
            lines.append('    A5Ext::AddressLibrary::DllEntry ' + row['slot'] + ' = &A5Ext::AddressLibrary::Unbound;')
        lines += ['}', '', '// Raw addresses for member-key lookup resolve during static initialization.',
                  '// Module::GetInstance() must be usable then; this is not executable validation.']
        for row in methods:
            value = hex(rvas.get(row['mangled_name'], 0))
            lines.append('A5Ext::AddressLibrary::AddressTemplate<' + value + ', A5Ext::AddressLibrary::DllEntry> ' + row['address_instance'] + ';')
        lines.append('')
        for row in methods:
            if row['smuggler_key']:
                value = row['address_instance'] + '.Get()' if template or row['mangled_name'] in rvas else '&A5Ext::AddressLibrary::Unbound'
                lines += ['template <>', 'A5Ext::AddressLibrary::DllEntry A5Ext::AddressLibrary::ValueSmuggler<' +
                          row['smuggler_key'] + ', A5Ext::AddressLibrary::DllEntry>::value = ' + value + ';']
            else:
                lines.append('// No ValueSmuggler for ' + row['qualified_name'] + ': ' + row['smuggler_omission'])
        lines += ['', 'namespace A5Ext::AddressLibrary {', '', 'template <>',
                  'class BindingStatic<' + owner + '> {', 'public:']
        if template:
            lines += ['    // Deliberate compile blocker: never run a zero-RVA binding.',
                      '    static_assert(false, "Unfinished binding template: fill every zero RVA and remove this assertion, or regenerate with --rva-map.");']
        lines.append('    BindingStatic() {')
        lines.append('        Logger::GlobalLog("Binding ' + owner + ' functions to their addresses in the executable.");')
        for row in methods:
            symbol = row['mangled_name']
            if template:
                lines.append('        ' + row['slot'] + ' = ' + row['address_instance'] + '.Get(); // TODO: verified RVA above')
            elif symbol in rvas:
                lines.append('        ' + row['slot'] + ' = ' + row['address_instance'] + '.Get();')
            else:
                lines += ['        // TODO: verified RVA for ' + row['qualified_name'] + ' ' + row['signature'],
                          '        // ' + row['slot'] + ' = ' + row['address_instance'] + '.Get();']
        lines.append('        Logger::GlobalLog("Binding '+ owner + ' functions complete.");')
        lines += ['    }', '};', '',
                  '// No global instance: call explicitly AFTER executable validation.',
                  '// Declared in the corresponding class header.',
                  'void Initialize_' + stem + 'Bindings() {',
                  '    static BindingStatic<' + owner + '> binding;', '    (void)binding;',
                  '}', '', '} // namespace A5Ext::AddressLibrary', '']
        outputs[stem + '.cpp'] = '\n'.join(lines)
    return outputs


def bindings_source(rows):
    lines = [
        '// Generated MSVC x64 manual import bindings. Compile this .cpp ONCE.',
        '// Link the .obj directly, or use /WHOLEARCHIVE if storing it in a .lib.',
        '// Do not also provide competing import-library definitions.',
        '// NULL slots MUST be initialized before any imported call/static initializer.',
        '// Imported declarations stay in your own headers; this file defines slots only.',
        '#include <cstddef>', '#include <cstdint>',
        'static_assert(sizeof(void*) == 8, "MSVC x64 bindings required");',
        'extern "C" {',
    ]
    for row in rows:
        lines.append('    std::uintptr_t ' + row['slot'] + ' = 0;')
    lines.append('}')
    for row in rows:
        option = '/alternatename:' + row['import_symbol'] + '=' + row['slot']
        lines.append('#pragma comment(linker, ' + json.dumps(option) + ')')
    lines += [
        'namespace AnnoGeneratedBindings {',
        'struct Binding { const char* symbol; std::uintptr_t* target; };',
        'Binding entries[] = {',
    ]
    for row in rows:
        lines.append('    {' + json.dumps(row['mangled_name']) + ', &' + row['slot'] + '},')
    lines += ['};', 'const std::size_t count = sizeof(entries) / sizeof(entries[0]);',
              '// After validating executable + signature: *entries[i].target = imageBase + verifiedRva;',
              '// Publish readiness only after ALL bindings are complete; do not rebind live slots.',
              '} // namespace AnnoGeneratedBindings', '']
    return '\n'.join(lines)


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    extra = []
    if '--' in argv:
        split = argv.index('--')
        argv, extra = argv[:split], argv[split + 1:]
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('source', type=Path)
    parser.add_argument('--clang', default='clang++', help='clang++ executable (not clang-cl)')
    parser.add_argument('--std', help='Override project language standard (manual default: c++20)')
    project_mode = parser.add_mutually_exclusive_group()
    project_mode.add_argument('--project', type=Path, help='Evaluate this VC++ project instead of discovering the nearest one')
    project_mode.add_argument('--no-msbuild', action='store_true', help='Disable project discovery and evaluation')
    parser.add_argument('--configuration', default='Release')
    parser.add_argument('--platform', default='x64')
    parser.add_argument('--compile-item', type=Path, help='Source file whose evaluated ClCompile settings apply to the header')
    parser.add_argument('--msbuild', help='MSBuild 17.8+ executable')
    parser.add_argument('--msbuild-property', action='append', default=[], metavar='NAME=VALUE')
    parser.add_argument('--solution-dir', type=Path)
    parser.add_argument('--match', action='append', default=[], help='Qualified-name substring; repeat for OR matching')
    parser.add_argument('--ast-filter', help='Clang AST name filter; use outer namespace to retain qualification')
    parser.add_argument('--all-functions', action='store_true')
    parser.add_argument('--json', type=Path, help='Write inventory here instead of stdout')
    parser.add_argument('--bindings', type=Path, help='Write generated slot definitions/aliases .cpp')
    parser.add_argument('--format', choices=['class', 'raw'], default='class')
    parser.add_argument('--output-dir', type=Path, help='Write one ClassName.cpp per class')
    parser.add_argument('--header', help='Override generated #include; declarations still go in each class declaring header')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--rva-map', type=Path, help='JSON object mapping exact decorated names to positive RVAs (integer or hex string)')
    mode.add_argument('--template', action='store_true', help='Zero-RVA class template with compile blocker (default without --rva-map)')
    parser.add_argument('--force', action='store_true', help='Allow replacing existing output files')
    args = parser.parse_args(argv)
    source = args.source.resolve(strict=True)
    executable = shutil.which(args.clang)
    if not executable:
        parser.error('clang++ not found; install LLVM or pass --clang PATH')
    for destination in (args.json, args.bindings):
        if destination and destination.resolve() == source:
            parser.error('An output path must not overwrite the input source')
    if args.json and args.bindings and args.json.resolve() == args.bindings.resolve():
        parser.error('JSON and C++ outputs must have different paths')
    if args.bindings and args.output_dir:
        parser.error('Choose --bindings or --output-dir')
    if args.output_dir and args.format != 'class':
        parser.error('--output-dir requires --format class')
    if args.template and args.format != 'class':
        parser.error('--template requires --format class')
    if args.platform.lower() != 'x64':
        parser.error('This generator targets x64; --platform must be x64')
    context_flags, standard, context_report = [], 'c++20', None
    try:
        project = None if args.no_msbuild else (args.project or nearest_project(source))
        if project:
            context_flags, standard, context_report = project_context(
                project, source, args.configuration, args.platform, args.msbuild,
                args.compile_item, args.msbuild_property, args.solution_dir, ignore_standard='/X' in extra)
        elif args.compile_item or args.msbuild or args.msbuild_property or args.solution_dir:
            parser.error('Project evaluation options require a discovered project or --project')
        # Translate CL-style extras separately; preserve the order of Clang options.
        manual_flags = []
        index = 0
        while index < len(extra):
            flag = extra[index]
            if flag.startswith('/'):
                chunk = [flag]
                if flag in ('/I', '/external:I', '/FI', '/D', '/U') and index + 1 < len(extra):
                    index += 1
                    chunk.append(extra[index])
                translated, ignored = msvc_preprocessing_options(chunk, Path.cwd())
                if ignored: raise ValueError('Unsupported manual MSVC option: ' + flag)
                manual_flags += translated
            else:
                if not flag.startswith(('-I', '-D', '-U', '-isystem', '-include', '-f', '-W', '-m', '-stdlib=', '-std=')):
                    raise ValueError('After -- use joined compiler options, e.g. -IC:/SDK/include -DFEATURE=1')
                manual_flags.append(flag)
            index += 1
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        parser.error(str(error))
    command = [executable, '--target=x86_64-pc-windows-msvc', '-x', 'c++',
               '-std=' + standard, '-fsyntax-only', '-Xclang', '-ast-dump=json'] + context_flags
    if args.ast_filter:
        command += ['-Xclang', '-ast-dump-filter', '-Xclang', args.ast_filter]
    command += manual_flags
    if args.std: command.append('-std=' + args.std)
    command.append(str(source))
    completed = subprocess.run(command, capture_output=True, text=True, encoding='utf-8', errors='replace')
    if completed.stderr:
        print(completed.stderr, end='', file=sys.stderr)
    if completed.returncode:
        return completed.returncode  # Never publish a misleading partial AST inventory.
    rows = extract(list(documents(completed.stdout)), args.match, args.all_functions, source)
    if not rows:
        print('No matching decorated declarations; no output files were written.', file=sys.stderr)
        return 2
    output_files, header_updates = {}, {}
    if args.bindings or args.output_dir:
        if args.format == 'class':
            rvas = {}
            if args.rva_map:
                mapping = json.loads(args.rva_map.read_text(encoding='utf-8-sig'))
                if not isinstance(mapping, dict):
                    parser.error('--rva-map must contain a JSON object')
                for symbol, value in mapping.items():
                    if isinstance(value, bool) or not isinstance(value, (str, int)):
                        parser.error('Each RVA must be a positive integer or hex string')
                    try:
                        rva = int(value, 0) if isinstance(value, str) else value
                    except ValueError:
                        parser.error('Invalid RVA for ' + symbol)
                    if not 0 < rva <= 0xffffffff:
                        parser.error('RVA out of PE32+ range for ' + symbol)
                    if symbol not in {row['mangled_name'] for row in rows}:
                        parser.error('RVA map symbol not selected: ' + symbol)
                    rvas[symbol] = rva
            headers = {}
            output_base = args.bindings.parent if args.bindings else args.output_dir
            for row in rows:
                path = Path(row['declaration_file']) if row.get('declaration_file') else None
                if path is None or path.suffix.lower() not in HEADERS or not path.is_file():
                    parser.error('Cannot locate a declaring header for ' + str(row['owner_class']) + '; use a source including its class definition')
                headers[row['owner_class']] = path
            includes = {owner: args.header or header_include(path, output_base)
                        for owner, path in headers.items()}
            try:
                generated = class_bindings(rows, includes, rvas, template=args.rva_map is None)
            except ValueError as error:
                parser.error(str(error))
            if args.bindings:
                if len(generated) != 1:
                    parser.error('--bindings requires one selected class; use --match or --output-dir')
                output_files[args.bindings] = next(iter(generated.values()))
            else:
                output_files = {args.output_dir / name: text for name, text in generated.items()}
            for row in rows:
                path = headers[row['owner_class']]
                header_updates.setdefault(path, []).append(row['binding_initializer'])
        else:
            output_files[args.bindings] = bindings_source(rows)
    if any(path.resolve() == source or (args.json and path.resolve() == args.json.resolve()) or
           (args.rva_map and path.resolve() == args.rva_map.resolve()) for path in output_files):
        parser.error('Generated output would overwrite an input or the JSON inventory')
    all_outputs = list(output_files) + ([args.json] if args.json else [])
    inputs = {source} | ({args.rva_map.resolve()} if args.rva_map else set())
    if any(path.resolve() in inputs for path in all_outputs):
        parser.error('An output would overwrite an input')
    if not args.force and any(path.exists() for path in all_outputs):
        parser.error('Output already exists; choose a new destination or use --force')
    if any(path.resolve() in header_updates for path in all_outputs):
        parser.error('An output would overwrite a class header')
    header_changes = {}
    for path, names in header_updates.items():
        before = path.read_bytes()
        try:
            after, inserted = initializer_declaration(before, names)
        except UnicodeDecodeError:
            parser.error('Class header must use UTF-8 (optional BOM): ' + str(path))
        header_changes[path] = (before, after, inserted)
    report = dict(schema_version=1, source=str(source), source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                  generation_mode=('template' if args.rva_map is None else 'rva-map') if args.format == 'class' else 'raw',
                  target='x86_64-pc-windows-msvc', command=command, msbuild=context_report, symbols=rows,
                  header_updates=[dict(path=str(path), initializers=names,
                                       before_sha256=hashlib.sha256(before).hexdigest(),
                                       after_sha256=hashlib.sha256(after).hexdigest())
                                  for path, (before, after, names) in header_changes.items()],
                  limitations=['Clang Microsoft ABI names; verify against your MSVC toolset.',
                               'ValueSmuggler<DllEntry> resolves during static initialization; cross-translation-unit dynamic initialization order is not guaranteed.',
                               'Module::GetInstance() must be usable at that point; resolving an address does not validate its native ABI or executable identity.',
                               'ValueSmuggler with another value type is a distinct specialization; this output defines DllEntry only.',
                               'Non-public, constructor/destructor or unsupported overload keys retain import slots but have an explicit smuggler_omission.',
                               'Only declarations with AST mangledName; dependent templates and implicit symbols are not enumerated.',
                               'Constructor/destructor thunk variants may need additional compiler-emitted references.',
                               'No game RVAs or native signatures are discovered.'])
    rendered = json.dumps(report, indent=2, ensure_ascii=False) + '\n'
    if args.json:
        args.json.write_text(rendered, encoding='utf-8')
    else:
        print(rendered, end='')
    if args.output_dir:
        args.output_dir.mkdir(parents=True, exist_ok=True)
    for path, content in output_files.items():
        path.write_text(content, encoding='utf-8')
    for path, (before, after, inserted) in header_changes.items():
        if path.read_bytes() != before:
            raise RuntimeError('Class header changed during generation: ' + str(path))
        if inserted:
            path.write_bytes(after)
    print('Extracted {} symbols.'.format(len(rows)), file=sys.stderr)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
