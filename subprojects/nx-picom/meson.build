project('nx-picom', 'c', version: '13',
        default_options: ['c_std=c11', 'warning_level=1'])

cc = meson.get_compiler('c')

add_project_arguments('-DPICOM_VERSION="v13"', '-DPICOM_FULL_VERSION="v13"', language: 'c')

if get_option('buildtype') == 'release'
	add_project_arguments('-DNDEBUG', language: 'c')
endif

if get_option('sanitize')
	sanitizers = ['address', 'undefined']
	if cc.has_argument('-fsanitize=integer')
		sanitizers += ['integer']
	endif
	if cc.has_argument('-fsanitize=nullability')
		sanitizers += ['nullability']
	endif
	add_project_arguments('-fsanitize='+','.join(sanitizers), language: 'c')
	add_project_link_arguments('-fsanitize='+','.join(sanitizers), language: 'c')
	if cc.has_argument('-fno-sanitize=unsigned-integer-overflow')
		add_project_arguments('-fno-sanitize=unsigned-integer-overflow', language: 'c')
	endif
	if cc.has_argument('-fno-sanitize=unsigned-shift-base')
		# uthash does a lot of this
		add_project_arguments('-fno-sanitize=unsigned-shift-base', language: 'c')
	endif
endif

if get_option('llvm_coverage')
	if cc.get_id() != 'clang'
		error('option \'llvm_coverage\' requires clang')
	endif
	coverage_flags = ['-fprofile-instr-generate', '-fcoverage-mapping']
	add_project_arguments(coverage_flags, language: 'c')
	add_project_link_arguments(coverage_flags, language: 'c')
endif

if get_option('modularize')
	if not cc.has_argument('-fmodules')
		error('option \'modularize\' requires clang')
	endif
	add_project_arguments(['-fmodules',
	                      '-fmodule-map-file='+
	                      meson.current_source_dir()+
	                      '/src/picom.modulemap'],
	                     language: 'c')
endif

add_project_arguments('-D_GNU_SOURCE', language: 'c')

if cc.has_header('stdc-predef.h')
	add_project_arguments('-DHAS_STDC_PREDEF_H', language: 'c')
endif

if get_option('warning_level') != '0'
  warns = [ 'cast-function-type', 'ignored-qualifiers', 'missing-parameter-type',
            'nonnull', 'shadow', 'no-type-limits', 'old-style-declaration', 'override-init',
            'sign-compare', 'type-limits', 'uninitialized', 'shift-negative-value',
            'unused-but-set-parameter', 'unused-parameter', 'implicit-fallthrough=2',
            'no-unknown-warning-option', 'no-missing-braces', 'conversion', 'empty-body',
            'no-c2x-extensions' ]
  bad_warns_ubsan = [
    'no-format-overflow' # see gcc bug 87884, enabling UBSAN makes gcc spit out spurious warnings
                         # (if you saw this comment, went and checked gcc bugzilla, and found out
                         # bug has been fixed, please open a PR to remove this).
  ]
  if get_option('b_sanitize').contains('undefined') and cc.get_id() == 'gcc'
    warns = warns + bad_warns_ubsan
  endif
  foreach w : warns
          if cc.has_argument('-W'+w)
                  add_project_arguments('-W'+w, language: 'c')
          endif
  endforeach
endif

test_h_dep = subproject('test.h').get_variable('test_h_dep')

subdir('src')

install_data('COPYING', 'CONTRIBUTORS', 'LICENSES/MIT', 'LICENSES/MPL-2.0',
             install_dir: get_option('datadir') / 'licenses' / 'nx-picom')
