"""Generator-only regressions; no game, native addresses or production headers changed."""
import importlib.util
from pathlib import Path
import unittest
import json
import tempfile
from unittest.mock import patch
from types import SimpleNamespace

spec=importlib.util.spec_from_file_location('bindings',Path(__file__).with_name('generate_msvc_bindings.py'))
bindings=importlib.util.module_from_spec(spec);spec.loader.exec_module(bindings)


class MSBuildContextTests(unittest.TestCase):
    def test_windows_quoting_and_case_sensitive_options(self):
        tokens = bindings.windows_arguments(r'/I"some path" /DNAME=\"hello\" /FI"forced file.h" /Fioutput.i /O2')
        flags, ignored = bindings.msvc_preprocessing_options(tokens, Path.cwd())
        self.assertIn('NAME="hello"', flags)
        self.assertIn(str((Path.cwd() / 'some path').resolve()), flags)
        self.assertIn(str((Path.cwd() / 'forced file.h').resolve()), flags)
        self.assertEqual(ignored, ['/Fioutput.i', '/O2'])
        self.assertEqual(bindings.windows_arguments('/DNAME="a""b"'), ['/DNAME=a"b'])

    def test_metadata_list_and_unresolved_properties(self):
        self.assertEqual(bindings.msbuild_list('"a;b";c%3Bd;;'), ['"a;b"', 'c;d'])
        with self.assertRaises(ValueError):
            bindings.setting_path('$(SolutionDir)include', Path.cwd())

    def test_evaluated_per_file_context_and_ambiguity(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            project = root / 'sample.vcxproj'
            project.write_text('<Project/>')
            items = [dict(FullPath=str(root / 'one.cpp'), AdditionalIncludeDirectories='inherited;"space dir"',
                          PreprocessorDefinitions='FIRST=1', UndefinePreprocessorDefinitions='_DLL', RuntimeLibrary='MultiThreadedDLL', LanguageStandard='stdcpp20'),
                     dict(FullPath=str(root / 'two.cpp'), PreprocessorDefinitions='SECOND=1')]
            properties = dict(MSBuildProjectDirectory=tmp, IncludePath='system include')
            response = SimpleNamespace(returncode=0, stdout=json.dumps(dict(Properties=properties, Items=dict(ClCompile=items))))
            with patch.object(bindings, 'find_msbuild', return_value='MSBuild.exe'), patch.object(bindings.subprocess, 'run', return_value=response) as run:
                with self.assertRaisesRegex(ValueError, 'multiple MSBuild compilation contexts'):
                    bindings.project_context(project, root / 'header.h', 'Release', 'x64')
                flags, standard, report = bindings.project_context(project, root / 'header.h', 'Release', 'x64', compile_item='one.cpp')
                self.assertIn('FIRST=1', flags)
                self.assertNotIn('SECOND=1', flags)
                self.assertIn('-D_DLL', flags)
                self.assertLess(flags.index('-D_DLL'), flags.index('-U'))
                self.assertEqual(standard, 'c++20')
                self.assertEqual(report['compile_item'], items[0]['FullPath'])
                self.assertFalse(any(arg.lower().startswith(('/t:', '-t:', '/restore', '-restore')) for arg in run.call_args.args[0]))
                # Direct source selection works without an explicit compile item.
                flags, _, _ = bindings.project_context(project, root / 'two.cpp', 'Release', 'x64')
                self.assertIn('SECOND=1', flags)
                self.assertIn(str(root / 'system include'), flags)
                flags, _, _ = bindings.project_context(project, root / 'two.cpp', 'Release', 'x64', ignore_standard=True)
                self.assertNotIn(str(root / 'system include'), flags)
                items[1]['AdditionalOptions'] = '/X /Iexplicit'
                response.stdout = json.dumps(dict(Properties=properties, Items=dict(ClCompile=items)))
                flags, _, _ = bindings.project_context(project, root / 'two.cpp', 'Release', 'x64')
                self.assertNotIn(str(root / 'system include'), flags)
                self.assertIn(str(root / 'explicit'), flags)

    def test_discovery_rejects_multiple_projects(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'one.vcxproj').touch()
            self.assertEqual(bindings.nearest_project(root / 'nested' / 'header.h'), root / 'one.vcxproj')
            (root / 'two.vcxproj').touch()
            with self.assertRaisesRegex(ValueError, 'Multiple nearby'):
                bindings.nearest_project(root / 'header.h')


class BindingTemplateTests(unittest.TestCase):
    def test_conditional_declaration_does_not_hide_required_forward(self):
        for condition in ('0', 'SOME_CONFIGURATION'):
            before=('#if '+condition+'\nnamespace A5Ext::AddressLibrary { void Initialize_TestBindings(); }\n#endif\n').encode()
            after,names=bindings.initializer_declaration(before,['Initialize_TestBindings'])
            self.assertEqual(names,['Initialize_TestBindings'])
            self.assertEqual(bindings.initializer_declaration(after,names),(after,[]))

    def test_inherited_using_overload_gets_a_typed_key(self):
        root=dict(kind='NamespaceDecl',name='Demo',inner=[dict(kind='CXXRecordDecl',name='Derived',tagUsed='struct',inner=[
            dict(kind='UsingDecl',name='Base::Run'),
            dict(kind='CXXMethodDecl',name='Run',mangledName='derived_run',type=dict(qualType='int (double)'),inner=[dict(kind='DLLImportAttr')])])])
        row=bindings.extract([root],[],False)[0]
        self.assertTrue(row['overloaded'])
        self.assertIn('static_cast<int (::Demo::Derived::*)(double)>',bindings.smuggler_key(row,row['overloaded'])[0])

    def test_namespace_scope_and_idempotence(self):
        before=b'namespace Outer { namespace A5Ext::AddressLibrary { void Initialize_TestBindings(); } }\n'
        after,names=bindings.initializer_declaration(before,['Initialize_TestBindings'])
        self.assertEqual(names,['Initialize_TestBindings'])
        self.assertTrue(after.endswith(b'namespace A5Ext::AddressLibrary {\n    void Initialize_TestBindings();\n}\n'))
        self.assertEqual(bindings.initializer_declaration(after,names),(after,[]))
        self.assertEqual(bindings.initializer_declaration(
            b'namespace A5Ext { namespace AddressLibrary { void Initialize_TestBindings(); }}',names)[1],[])

    def test_static_smuggler_and_explicit_import_binding(self):
        row=dict(owner_class='Demo::Example',method_name='Run',qualified_name='Demo::Example::Run',
                 kind='CXXMethodDecl',signature='int (int)',mangled_name='?Run@Example@Demo@@QEAAHH@Z',
                 import_symbol='__imp_?Run@Example@Demo@@QEAAHH@Z')
        output=bindings.class_bindings([row],'Example.hpp',{row['mangled_name']:0x1234})['Example.cpp']
        self.assertIn('AddressTemplate<0x1234, A5Ext::AddressLibrary::DllEntry> Example_run_address;',output)
        self.assertIn('ValueSmuggler<&::Demo::Example::Run, A5Ext::AddressLibrary::DllEntry>::value = Example_run_address.Get();',output)
        self.assertLess(output.index('::value ='),output.index('namespace A5Ext::AddressLibrary {'))
        self.assertIn('Example_run = &A5Ext::AddressLibrary::Unbound;',output)
        self.assertIn('Example_run = Example_run_address.Get();',output)
        self.assertNotIn('this->GetAddress',output)

    def test_overload_key_and_nonaddressable_members(self):
        row=dict(owner_class='Demo::Example',method_name='Run',kind='CXXMethodDecl',
                 signature='int (Alias *) const & noexcept',key_signature='int (::Demo::Item *) const & noexcept')
        key,reason=bindings.smuggler_key(row,True)
        self.assertIsNone(reason)
        self.assertIn('static_cast<int (::Demo::Example::*)(::Demo::Item *) const & noexcept>',key)
        row['member_access']='private'
        self.assertIsNone(bindings.smuggler_key(row,False)[0])
        row['kind']='CXXConstructorDecl'
        self.assertIsNone(bindings.smuggler_key(row,False)[0])

    def test_partial_map_leaves_unmapped_smuggler_unbound(self):
        row=dict(owner_class='Demo::Example',method_name='Run',qualified_name='Demo::Example::Run',
                 kind='CXXMethodDecl',signature='void ()',mangled_name='symbol',import_symbol='__imp_symbol')
        output=bindings.class_bindings([row],'Example.hpp',{})['Example.cpp']
        self.assertIn('::value = &A5Ext::AddressLibrary::Unbound;',output)
        self.assertNotIn('::value = Example_run_address.Get()',output)
        output=bindings.class_bindings([row],'Example.hpp',{},template=True)['Example.cpp']
        self.assertIn('static_assert(false',output)
        self.assertIn('::value = Example_run_address.Get()',output)


if __name__=='__main__':unittest.main()
