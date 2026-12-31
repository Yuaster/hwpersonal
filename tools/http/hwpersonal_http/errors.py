"""Error types shared by the HTTP service layers."""


class RequestError(Exception):
    """An expected request/processing error mapped to an HTTP status."""

    def __init__(self, status: int, message: str) -> None:
        super().__init__(message)
        self.status = status
        self.message = message
