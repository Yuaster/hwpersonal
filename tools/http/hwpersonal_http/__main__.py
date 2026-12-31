"""Allow running the service with ``python -m hwpersonal_http``."""

from .cli import main


if __name__ == "__main__":
    raise SystemExit(main())
