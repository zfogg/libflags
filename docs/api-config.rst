Configuration files
===================

``flags_config_load_toml`` and ``flags_config_write_toml`` handle TOML files.
``flags_config_load_json`` and ``flags_config_write_json`` handle JSON files.
Both formats use schema configuration keys and fall back to canonical option
names. Dots in JSON configuration keys select nested objects. For example, a
schema key of ``network.port`` maps to ``{"network": {"port": 8080}}``.

Configuration API
-----------------

.. c:autodoc:: libflags/config.h
