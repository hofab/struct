project('struct', 'c', version : '0.0.1',
        default_options: ['c_std=c11'])
priv_sources = []
test_sources = []

# includes
subdir('src')
incdir = include_directories('inc')

# build the executable
executable('struct_test', [priv_sources, test_sources], include_directories: incdir)

