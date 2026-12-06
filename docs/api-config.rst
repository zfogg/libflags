Configuration files
===================

Use ``flags_config_load`` and ``flags_config_write`` with an explicit format
or with ``FLAGS_CONFIG_AUTO``. Automatic selection uses the extensions
``.toml``, ``.json``, ``.yaml``, and ``.yml`` without regard to case. Use an
explicit format for an extensionless path or ``-`` for standard input or output.
The format-specific functions are also available.
``flags_config_discover`` searches the platform's configuration directories
for a basename and returns matches in priority order. Matches with different
extensions cause a conflict, including ``.yaml`` and ``.yml``.
All three formats use schema configuration keys and fall back to canonical
option names. Dots in JSON and YAML configuration keys address nested mappings.
For example, the schema key ``network.port`` selects ``port`` within
``network``. YAML input must contain a single mapping document.

Configuration API
-----------------

.. c:autodoc:: libflags/config.h
