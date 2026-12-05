Configuration files
===================

``flags_config_load_toml`` and ``flags_config_write_toml`` handle TOML files.
``flags_config_load_json`` and ``flags_config_write_json`` handle JSON files.
``flags_config_load_yaml`` and ``flags_config_write_yaml`` handle YAML 1.2 files.
All three formats use schema configuration keys and fall back to canonical
option names. Dots in JSON and YAML configuration keys address nested mappings.
For example, the schema key ``network.port`` selects ``port`` within
``network``. YAML input must contain a single mapping document.

Configuration API
-----------------

.. c:autodoc:: libflags/config.h
