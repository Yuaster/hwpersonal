"""Shared constants for the hwpersonal HTTP service."""

VERSION = "0.1"
DEFAULT_HOST = "127.0.0.1"
DEFAULT_PORT = 8080
DEFAULT_TIMEOUT_SECONDS = 120.0
MAX_REQUEST_BODY_BYTES = 1024 * 1024

VIEWS = (
    "facts",
    "traits",
    "runtime",
    "runtime-traits",
    "complete-traits",
    "topology",
)
TRAIT_ONLY_PARTS = frozenset({"cpu_capability", "combined_cpu"})
STATIC_VIEWS = frozenset({"facts", "traits", "complete-traits", "topology"})
RUNTIME_VIEWS = frozenset({"runtime", "runtime-traits", "complete-traits"})
ALLOWED_CONFIG_KEYS = frozenset({"version", "default_enabled", "collectors", "_comment"})
